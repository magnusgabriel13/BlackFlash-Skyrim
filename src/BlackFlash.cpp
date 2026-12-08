#include "PCH.h"

#include "BlackFlash.h"
#include "Settings.h"

// Black Flash: a hook on Character::HandleHealthDamage (0x104) marks the impact of the player's melee hit;
// an input sink records the attack press; a press inside the window => 4x damage, a freeze via
// Character::UpdateAnimation (0x7D) with delta 0 + paused AI, a black/red shader, camera shake and a message.

namespace BlackFlash
{
	namespace
	{
		using Clock = std::chrono::steady_clock;

		float Ms(Clock::duration d)
		{
			return std::chrono::duration<float, std::milli>(d).count();
		}

		struct Contact
		{
			RE::ActorHandle   target;
			float             damage{ 0.0f };
			Clock::time_point time;
			bool              done{ false };
		};

		std::mutex                       g_lock;
		std::vector<Contact>             g_contacts;
		std::optional<Clock::time_point> g_lastPress;
		std::optional<Clock::time_point> g_lastFlash;
		std::optional<Clock::time_point> g_zoneUntil;
		std::optional<Clock::time_point> g_lastMeleeState;
		std::unordered_map<RE::FormID, Clock::time_point> g_lastContactByTarget;
		int                              g_streak{ 0 };  // consecutive Black Flashes

		// --- Dismemberment when a Black Flash kills ---
		struct Gore
		{
			RE::ActorHandle handle;
			float           wait{ 0.0f };      // wait for the actor to actually die before dismembering
			float           remaining{ 0.0f }; // seconds spent reapplying the zero scale to the limbs
			bool            applied{ false };
			float           cullIn{ -1.0f };   // creature: vanishes after this (s); <0 = does not vanish
			bool            culled{ false };
			float           headLaunchFor{ 0.0f };  // humanoid: keep trying to launch the head for up to X s
		};
		std::mutex        g_goreLock;
		std::vector<Gore> g_gore;

		constexpr const char* kLimbBones[] = {
			"NPC L UpperArm [LUar]", "NPC R UpperArm [RUar]",
			"NPC L Thigh [LThg]", "NPC R Thigh [RThg]",
		};
		constexpr const char* kHeadBone = "NPC Head [Head]";

		struct Frozen
		{
			RE::ActorHandle handle;
			float           remaining{ 0.0f };
			bool            aiPaused{ false };
			RE::NiPoint3    pos;    // where the actor stood when the Black Flash landed
			RE::NiPoint3    angle;  // and which way it was facing
		};

		std::mutex                             g_frozenLock;
		std::unordered_map<RE::FormID, Frozen> g_frozen;
		std::atomic<std::size_t>               g_frozenCount{ 0 };

		RE::TESEffectShader* g_shader{ nullptr };
		RE::FormID           g_soundID{ 0 };

		// blood forms from Skyrim.esm (resolved in OnDataLoaded)
		RE::BGSArtObject*     g_artDecapSpray{ nullptr };  // BloodSprayDecap01
		RE::BGSArtObject*     g_artBigSpray{ nullptr };    // BloodSprayWereWolfEat01
		RE::BGSImpactDataSet* g_ipdsSpray{ nullptr };      // BloodSprayImpactSetRed
		RE::BGSExplosion*     g_explDecals{ nullptr };     // BloodDecalPlaceExplosion

		RE::TESForm* LookupFormString(const std::string& a_str)
		{
			const auto bar = a_str.find('|');
			if (bar == std::string::npos) {
				return nullptr;
			}
			const auto plugin = a_str.substr(0, bar);
			RE::FormID localID = 0;
			try {
				localID = static_cast<RE::FormID>(std::stoul(a_str.substr(bar + 1), nullptr, 16));
			} catch (...) {
				return nullptr;
			}
			auto dh = RE::TESDataHandler::GetSingleton();
			return dh ? dh->LookupForm(localID & 0x00FFFFFF, plugin) : nullptr;
		}

		RE::Color ToColor(std::uint32_t a_rgb)
		{
			RE::Color c;
			c.red = static_cast<std::uint8_t>((a_rgb >> 16) & 0xFF);
			c.green = static_cast<std::uint8_t>((a_rgb >> 8) & 0xFF);
			c.blue = static_cast<std::uint8_t>(a_rgb & 0xFF);
			c.alpha = 0;
			return c;
		}

		std::uint32_t& RawFlags(RE::EffectShaderData& a_data)
		{
			static_assert(sizeof(a_data.flags) == sizeof(std::uint32_t));
			return *reinterpret_cast<std::uint32_t*>(&a_data.flags);
		}

		using SFlags = RE::EffectShaderData::Flags;
		constexpr std::uint32_t F(SFlags f) { return static_cast<std::uint32_t>(f); }

		bool IsMeleeState(RE::ATTACK_STATE_ENUM a_state)
		{
			using S = RE::ATTACK_STATE_ENUM;
			switch (a_state) {
			case S::kSwing:
			case S::kHit:
			case S::kNextAttack:
			case S::kFollowThrough:
				return true;
			case S::kBash:
				return Settings::Get().allowBash;
			default:
				return false;
			}
		}

		bool IsRangedState(RE::ATTACK_STATE_ENUM a_state)
		{
			return static_cast<std::uint32_t>(a_state) >= static_cast<std::uint32_t>(RE::ATTACK_STATE_ENUM::kBowDraw);
		}

		float CurrentWindowScale(Clock::time_point a_now)
		{
			const auto& st = Settings::Get();
			if (st.zoneEnabled && g_zoneUntil && a_now < *g_zoneUntil) {
				return (std::max)(1.0f, st.zoneWindowMultiplier);
			}
			return 1.0f;
		}

		bool CooldownReady(Clock::time_point a_now)
		{
			const auto cd = Settings::Get().cooldownSec;
			return cd <= 0.0f || !g_lastFlash || Ms(a_now - *g_lastFlash) >= cd * 1000.0f;
		}

		// --- Press history (for the window and for the timing debug) ---
		struct Press
		{
			Clock::time_point                time;
			bool                             valid{ false };     // passed the anti-spam check
			float                            sincePrevMs{ -1.0f };
			std::optional<Clock::time_point> usedAt;              // already triggered a Black Flash
		};
		std::vector<Press>               g_presses;               // latest presses (newest last)
		std::optional<Clock::time_point> g_sessionStart;

		float RelMs(Clock::time_point a_t)
		{
			if (!g_sessionStart) {
				g_sessionStart = a_t;
			}
			return Ms(a_t - *g_sessionStart);
		}

		void ShowDebug(std::string a_text)
		{
			logger::info("[timing] {}", a_text);
			if (auto task = SKSE::GetTaskInterface()) {
				task->AddTask([t = std::move(a_text)]() { RE::SendHUDMessage::ShowHUDMessage(t.c_str(), nullptr, false); });
			}
		}

		// explains why an impact did not become a Black Flash
		void ReportMiss(const Contact& a_c, Clock::time_point a_now)
		{
			const auto& st = Settings::Get();
			const float before = st.windowBeforeMs * CurrentWindowScale(a_now);
			const float after = st.windowAfterMs * CurrentWindowScale(a_now);
			std::string name = "?";
			if (auto a = a_c.target.get()) {
				name = a->GetName();
			}

			const Press* best = nullptr;
			float        bestOff = 0.0f;
			for (const auto& p : g_presses) {
				const float off = Ms(p.time - a_c.time);
				if (std::fabs(off) <= 400.0f && (!best || std::fabs(off) < std::fabs(bestOff))) {
					best = &p;
					bestOff = off;
				}
			}
			std::string msg;
			if (!best) {
				msg = "No press near the impact";
			} else if (bestOff >= -before && bestOff <= after) {
				// press INSIDE the window that was rejected: say why
				if (!best->valid) {
					msg = std::format("Rejected {:+.0f}ms: anti-spam ({:.0f}ms after the previous press, minimum {:.0f})", bestOff, best->sincePrevMs, st.antiSpamMs);
				} else if (best->usedAt && Ms(a_c.time - *best->usedAt) > 50.0f) {
					msg = std::format("Rejected {:+.0f}ms: press already used by another Black Flash", bestOff);
				} else if (!CooldownReady(a_c.time)) {
					msg = std::format("Rejected {:+.0f}ms: cooldown", bestOff);
				} else {
					msg = std::format("Rejected {:+.0f}ms: unknown reason (BUG, please send the log)", bestOff);
				}
			} else {
				msg = std::format("Missed: {:+.0f}ms (window -{:.0f}/+{:.0f})", bestOff, before, after);
			}
			ShowDebug(std::format("{} | {}", msg, name));
		}

		void PruneContacts(Clock::time_point a_now)
		{
			const float maxAge = (std::max)(0.0f, Settings::Get().windowAfterMs * CurrentWindowScale(a_now)) + 50.0f;
			std::erase_if(g_contacts, [&](const Contact& c) {
				if (c.done) {
					return true;
				}
				if (Ms(a_now - c.time) > maxAge) {
					if (Settings::Get().debugTiming) {
						ReportMiss(c, a_now);
					}
					// a hit that landed without a Black Flash breaks the streak (unless the same swing flashed on another target)
					const bool sameSwingFlash = g_lastFlash && std::fabs(Ms(c.time - *g_lastFlash)) < 150.0f;
					if (!sameSwingFlash && g_streak > 0) {
						if (Settings::Get().debugLog) {
							logger::info("Black Flash streak broken at {}", g_streak);
						}
						g_streak = 0;
					}
					return true;
				}
				return false;
			});
		}

		bool IsFrozen(RE::FormID a_id)
		{
			std::lock_guard lock(g_frozenLock);
			return g_frozen.contains(a_id);
		}

		void Freeze(RE::Actor* a_actor)
		{
			const auto& st = Settings::Get();
			bool pauseAI = false;
			{
				std::lock_guard lock(g_frozenLock);
				auto [it, inserted] = g_frozen.try_emplace(a_actor->GetFormID());
				if (inserted) {
					// snapshot of the moment of the Black Flash; restored when the freeze ends
					pauseAI = st.pauseAI && a_actor->IsAIEnabled();
					it->second.handle = a_actor->GetHandle();
					it->second.aiPaused = pauseAI;
					it->second.pos = a_actor->GetPosition();
					it->second.angle = a_actor->data.angle;
				}
				it->second.remaining = st.freezeSeconds;
				g_frozenCount.store(g_frozen.size());
			}
			if (pauseAI) {
				a_actor->EnableAI(false);
			}
		}

		// puts the actor back exactly where (and facing where) it was when the Black Flash landed
		void RestoreSnapshot(RE::Actor* a_actor, const Frozen& a_f)
		{
			if (!a_actor || a_actor->IsDead()) {
				return;
			}
			const auto cur = a_actor->GetPosition();
			if (cur.GetDistance(a_f.pos) > 1.0f) {
				a_actor->SetPosition(a_f.pos, true);
			}
			a_actor->SetAngle(a_f.angle);
		}

		void ReleaseFrozen(std::vector<Frozen>&& a_list, bool a_now)
		{
			if (a_list.empty()) {
				return;
			}
			auto release = [list = std::move(a_list)]() {
				for (const auto& f : list) {
					if (auto actor = f.handle.get()) {
						RestoreSnapshot(actor.get(), f);
						if (f.aiPaused) {
							actor->EnableAI(true);
						}
					}
				}
			};
			if (a_now) {
				release();
			} else if (auto task = SKSE::GetTaskInterface()) {
				task->AddTask(std::move(release));
			}
		}

		void TickFrozen(float a_delta)
		{
			if (g_frozenCount.load() == 0 || a_delta <= 0.0f) {
				return;
			}
			std::vector<Frozen> toRelease;
			{
				std::lock_guard lock(g_frozenLock);
				for (auto it = g_frozen.begin(); it != g_frozen.end();) {
					it->second.remaining -= a_delta;
					if (it->second.remaining <= 0.0f) {
						toRelease.push_back(it->second);
						it = g_frozen.erase(it);
					} else {
						++it;
					}
				}
				g_frozenCount.store(g_frozen.size());
			}
			ReleaseFrozen(std::move(toRelease), false);
		}

		// releases every frozen actor (snapshot restored, AI back on)
		void UnfreezeAll(bool a_now)
		{
			std::vector<Frozen> toRelease;
			{
				std::lock_guard lock(g_frozenLock);
				for (auto& [id, f] : g_frozen) {
					toRelease.push_back(f);
				}
				g_frozen.clear();
				g_frozenCount.store(0);
			}
			ReleaseFrozen(std::move(toRelease), a_now);
		}

		void CollapseBone(RE::NiAVObject* a_root, const char* a_name)
		{
			if (auto bone = a_root->GetObjectByName(a_name)) {
				if (bone->local.scale > 0.01f) {
					bone->local.scale = 0.001f;
					RE::NiUpdateData ud;
					bone->Update(ud);
				}
			}
		}

		void SprayBlood(RE::Actor* a_actor, RE::NiAVObject* a_root, const char* a_boneName, RE::BGSArtObject* a_blood, RE::BGSImpactDataSet* a_impact)
		{
			auto bone = a_root->GetObjectByName(a_boneName);
			if (!bone) {
				return;
			}
			// the spray comes out of the "stump": the bone's parent (shoulder/hip/neck), which keeps its scale
			RE::NiAVObject* attach = bone->parent ? static_cast<RE::NiAVObject*>(bone->parent) : bone;
			if (a_blood) {
				a_actor->ApplyArtObject(a_blood, Settings::Get().goreBloodSeconds, nullptr, false, false, attach);
			}
			if (a_impact) {
				if (auto im = RE::BGSImpactManager::GetSingleton()) {
					const char* attachName = attach->name.c_str();
					for (int i = 0; i < 3; ++i) {
						RE::NiPoint3 dir{ (i - 1) * 0.5f, 0.0f, -1.0f };
						im->PlayImpactEffect(a_actor, a_impact, attachName, dir, 256.0f, false, false);
					}
				}
			}
		}

		// finds the first havok rigid body inside a node
		RE::bhkRigidBody* FindRigidBody(RE::NiAVObject* a_obj, int a_depth = 0)
		{
			if (!a_obj || a_depth > 8) {
				return nullptr;
			}
			if (auto col = a_obj->GetCollisionObject()) {
				if (auto rb = col->GetRigidBody()) {
					return rb;
				}
			}
			if (auto node = a_obj->AsNode()) {
				for (auto& child : node->GetChildren()) {
					if (auto rb = FindRigidBody(child.get(), a_depth + 1)) {
						return rb;
					}
				}
			}
			return nullptr;
		}

		// launches the severed head (the loose object the engine creates) away from the player
		bool LaunchSeveredHead(RE::Actor* a_actor)
		{
			auto mh = a_actor->GetMiddleHighProcess();
			if (!mh) {
				return false;
			}
			for (auto d = mh->headDeferredHideLimb; d; d = d->next) {
				auto rb = d->dismemberedLimbRoot ? FindRigidBody(d->dismemberedLimbRoot.get()) : nullptr;
				if (!rb) {
					continue;
				}
				RE::NiPoint3 dir{ 0.0f, 0.0f, 0.0f };
				if (auto player = RE::PlayerCharacter::GetSingleton()) {
					dir = a_actor->GetPosition() - player->GetPosition();
				}
				dir.z = 0.0f;
				const float len = std::sqrt(dir.x * dir.x + dir.y * dir.y);
				if (len > 0.01f) {
					dir.x /= len;
					dir.y /= len;
				}
				const float speed = Settings::Get().headLaunchSpeed;  // havok units/s (~1 m/s)
				rb->SetLinearVelocity(RE::hkVector4(dir.x * speed, dir.y * speed, speed * 0.8f, 0.0f));
				rb->SetAngularVelocity(RE::hkVector4(12.0f, -8.0f, 6.0f, 0.0f));
				return true;
			}
			return false;
		}

		// humanoid = NPC skeleton with a head, arms and legs (humans, elves, draugr, falmer...)
		bool IsHumanoid(RE::NiAVObject* a_root)
		{
			if (!a_root->GetObjectByName(kHeadBone)) {
				return false;
			}
			for (auto name : kLimbBones) {
				if (!a_root->GetObjectByName(name)) {
					return false;
				}
			}
			return true;
		}

		void CollectNodeNames(RE::NiAVObject* a_obj, std::vector<std::string>& a_out, int a_depth)
		{
			if (!a_obj || a_depth > 12) {
				return;
			}
			auto node = a_obj->AsNode();
			if (!node) {
				return;
			}
			if (!node->name.empty()) {
				a_out.emplace_back(node->name.c_str());
			}
			for (auto& child : node->GetChildren()) {
				CollectNodeNames(child.get(), a_out, a_depth + 1);
			}
		}

		// loot of a creature that is about to vanish: dropped on the ground (default) or given to the player
		void HandleLoot(RE::Actor* a_actor)
		{
			const bool toPlayer = Settings::Get().creatureLootToPlayer;
			auto       player = RE::PlayerCharacter::GetSingleton();
			auto       inv = a_actor->GetInventory([](RE::TESBoundObject& a_obj) { return a_obj.GetPlayable(); });
			const auto pos = a_actor->GetPosition() + RE::NiPoint3{ 0.0f, 0.0f, 40.0f };
			int        moved = 0;
			for (auto& [obj, data] : inv) {
				if (!obj || data.first <= 0) {
					continue;
				}
				if (toPlayer && player) {
					a_actor->RemoveItem(obj, data.first, RE::ITEM_REMOVE_REASON::kStoreInContainer, nullptr, player);
				} else {
					a_actor->RemoveItem(obj, data.first, RE::ITEM_REMOVE_REASON::kDropping, nullptr, nullptr, &pos);
				}
				++moved;
			}
			logger::info("Loot of {}: {} items {}", a_actor->GetName(), moved, toPlayer ? "given to the player" : "dropped on the ground");
		}

		// "global" blood: a big spray on the body + decals scattered on the ground around it
		void BloodBurst(RE::Actor* a_actor, RE::NiAVObject* a_attach, int a_decals)
		{
			if (g_artBigSpray && a_attach) {
				a_actor->ApplyArtObject(g_artBigSpray, Settings::Get().goreBloodSeconds, nullptr, false, false, a_attach);
			}
			if (g_explDecals) {
				for (int i = 0; i < a_decals; ++i) {
					a_actor->PlaceObjectAtMe(g_explDecals, false);
				}
			}
		}
		// creatures: no dismemberment (the game handles it badly), just a blood explosion (and the body vanishes)
		bool ExplodeCreature(RE::Actor* a_actor, RE::NiAVObject* a_root, RE::BGSArtObject* a_blood, RE::BGSImpactDataSet* a_impact)
		{
			const auto& st = Settings::Get();
			auto        race = a_actor->GetRace();
			const bool  dragon = race && race->HasKeywordString("ActorTypeDragon");
			const bool  vanish = st.creatureExplode && !dragon && !a_actor->IsEssential();

			// blood on several skeleton nodes (up to 10), twice as many sprays as humanoids
			std::vector<std::string> nodes;
			CollectNodeNames(a_root, nodes, 0);
			std::vector<std::string> picked;
			if (!nodes.empty()) {
				const std::size_t want = (std::min)(static_cast<std::size_t>(10), nodes.size());
				for (std::size_t i = 0; i < want; ++i) {
					picked.push_back(nodes[i * nodes.size() / want]);
				}
			}
			if (auto im = RE::BGSImpactManager::GetSingleton(); im && a_impact) {
				int k = 0;
				for (const auto& name : picked) {
					for (int j = 0; j < 3; ++j, ++k) {
						const float  ang = static_cast<float>(k) * 0.7f;
						RE::NiPoint3 dir{ std::cos(ang), std::sin(ang), (j == 0) ? -1.0f : -0.3f };
						im->PlayImpactEffect(a_actor, a_impact, name.c_str(), dir, 384.0f, false, false);
					}
				}
			}
			if (a_blood) {
				for (const auto& name : picked) {
					if (auto n = a_root->GetObjectByName(name)) {
						a_actor->ApplyArtObject(a_blood, st.goreBloodSeconds, nullptr, false, false, n);
					}
				}
			}

			// the race's own "gib" explosion, only if it deals no damage
			RE::BGSExplosion* gib = nullptr;
			if (auto race = a_actor->GetRace(); race && race->bodyPartData) {
				for (auto part : race->bodyPartData->parts) {
					if (!part) {
						continue;
					}
					for (auto e : { part->data.explosion, part->data.dismemberExplosion }) {
						if (e && e->data.damage <= 0.0f) {
							gib = e;
							break;
						}
					}
					if (gib) {
						break;
					}
				}
			}
			if (gib) {
				a_actor->PlaceObjectAtMe(gib, false);
			}

			// lots of blood: a big spray on the body (shows before it vanishes) and decals on the ground
			BloodBurst(a_actor, a_root, 6);
			if (vanish) {
				HandleLoot(a_actor);
			}
			logger::info("{} exploded in blood from a Black Flash (creature, gib={}, body vanishes={}, dragon={})",
				a_actor->GetName(), gib != nullptr, vanish, dragon);
			return vanish;
		}

		// returns true if the body should vanish (exploded creature)
		bool Dismember(RE::Actor* a_actor, Gore& a_gore)
		{
			auto root = a_actor->Get3D();
			if (!root) {
				return false;
			}
			auto                  race = a_actor->GetRace();
			RE::BGSArtObject*     blood = g_artDecapSpray ? g_artDecapSpray : (race ? race->dismemberBlood : nullptr);
			RE::BGSImpactDataSet* impact = g_ipdsSpray;
			if (race && race->bodyPartData) {
				for (auto part : race->bodyPartData->parts) {
					if (!impact && part && part->data.dismemberImpactDataSet) {
						impact = part->data.dismemberImpactDataSet;
						break;
					}
				}
			}
			if (!impact && race) {
				impact = race->impactDataSet;
			}

			if (!IsHumanoid(root)) {
				return ExplodeCreature(a_actor, root, blood, impact);
			}

			// head: the engine's real decapitation (with the gore stump); if that fails, shrink the head
			const bool decapitated = a_actor->Decapitate();
			if (decapitated && Settings::Get().headLaunchSpeed > 0.0f) {
				a_gore.headLaunchFor = 2.0f;  // the loose head shows up a few frames later
			}
			if (!decapitated) {
				CollapseBone(root, kHeadBone);
			}
			SprayBlood(a_actor, root, kHeadBone, blood, impact);

			for (auto name : kLimbBones) {
				SprayBlood(a_actor, root, name, blood, impact);
				CollapseBone(root, name);
			}
			BloodBurst(a_actor, root->GetObjectByName("NPC Spine2 [Spn2]") ? root->GetObjectByName("NPC Spine2 [Spn2]") : root, 3);
			logger::info("{} dismembered by a Black Flash (decapitated={}, spray={}, impact={})", a_actor->GetName(), decapitated, blood != nullptr, impact != nullptr);
			return false;
		}

		void QueueGore(RE::Actor* a_actor)
		{
			std::lock_guard lock(g_goreLock);
			g_gore.push_back(Gore{ a_actor->GetHandle(), 2.0f, 15.0f, false });
		}

		// runs in the player's update (main thread)
		void TickGore(float a_delta)
		{
			std::lock_guard lock(g_goreLock);
			if (g_gore.empty() || a_delta <= 0.0f) {
				return;
			}
			for (auto& g : g_gore) {
				auto ptr = g.handle.get();
				auto actor = ptr.get();
				if (!actor) {
					g.remaining = 0.0f;
					continue;
				}
				if (!g.applied) {
					g.wait -= a_delta;
					if (actor->IsDead()) {
						if (Dismember(actor, g)) {
							g.cullIn = 0.35f;  // let the blood spray show before the body vanishes
						}
						g.applied = true;
					} else if (g.wait <= 0.0f) {
						g.remaining = 0.0f;  // did not die (essential etc.)
					}
					continue;
				}
				if (g.headLaunchFor > 0.0f) {
					g.headLaunchFor -= a_delta;
					if (LaunchSeveredHead(actor)) {
						logger::info("Head of {} launched", actor->GetName());
						g.headLaunchFor = 0.0f;
					} else if (g.headLaunchFor <= 0.0f) {
						logger::info("Head of {}: no loose object found to launch", actor->GetName());
					}
				}
				// the ragdoll may restore the bone scale: keep reapplying it for a while
				g.remaining -= a_delta;
				auto root = actor->Get3D();
				if (!root) {
					continue;
				}
				if (g.culled || g.cullIn >= 0.0f) {
					g.cullIn -= a_delta;
					if (g.cullIn <= 0.0f || g.culled) {
						root->SetAppCulled(true);  // the creature's body vanishes in the explosion
						g.culled = true;
					}
					continue;
				}
				for (auto name : kLimbBones) {
					CollapseBone(root, name);
				}
			}
			std::erase_if(g_gore, [](const Gore& g) { return g.remaining <= 0.0f; });
		}

		void Execute(RE::ActorHandle a_target, float a_damage, int a_level)
		{
			auto targetPtr = a_target.get();
			if (!targetPtr) {
				return;
			}
			RE::Actor* target = targetPtr.get();
			const auto& st = Settings::Get();
			auto       player = RE::PlayerCharacter::GetSingleton();

			// 1st = x4, 2nd = x8, 3rd = x16... (base multiplier * factor^(level-1))
			const int   doublings = (std::min)((std::max)(a_level - 1, 0), 30);
			const float mult = st.damageMultiplier * std::pow((std::max)(1.0f, st.streakDamageFactor), static_cast<float>(doublings));
			const float extra = a_damage * (mult - 1.0f);

			const bool wasAlive = !target->IsDead();
			if (wasAlive && extra > 0.0f) {
				target->AsActorValueOwner()->DamageActorValue(RE::ActorValue::kHealth, extra);
			}
			const bool killed = wasAlive &&
			                    (target->IsDead() || target->AsActorValueOwner()->GetActorValue(RE::ActorValue::kHealth) <= 0.0f);
			if (killed && st.goreOnKill) {
				QueueGore(target);
			}

			if (st.useEffectShader && g_shader) {
				target->ApplyEffectShader(g_shader, st.effectSeconds);
				if (st.playerAura && player) {
					player->ApplyEffectShader(g_shader, st.playerAuraSeconds);
				}
			}

			if (st.cameraShakeStrength > 0.0f && player) {
				RE::ShakeCamera(st.cameraShakeStrength, player->GetPosition(), st.cameraShakeSeconds);
			}

			if (st.showNotification) {
				std::string text = st.notificationText;
				if (a_level >= 2 && !st.streakText.empty()) {
					text = st.streakText;
					if (const auto p = text.find("{n}"); p != std::string::npos) {
						text.replace(p, 3, std::to_string(a_level));
					}
				}
				if (!text.empty()) {
					RE::SendHUDMessage::ShowHUDMessage(text.c_str());
				}
			}

			if (g_soundID != 0) {
				// play the sound in 3D at the target's position (Play(FormID) without a position can be inaudible)
				auto audio = RE::BSAudioManager::GetSingleton();
				auto sndr = RE::TESForm::LookupByID<RE::BGSSoundDescriptorForm>(g_soundID);
				if (audio && sndr) {
					RE::BSSoundHandle handle;
					if (audio->GetSoundHandle(handle, sndr)) {
						handle.SetPosition(target->GetPosition());
						if (auto node = target->Get3D()) {
							handle.SetObjectToFollow(node);
						}
						handle.Play();
					}
				}
			}

			if (!killed && !target->IsDead() && st.freezeSeconds > 0.0f) {
				Freeze(target);
			}

			logger::info("BLACK FLASH #{} on {} (base damage {:.1f}, x{:.0f}, extra {:.1f}{})",
				a_level, target->GetName(), a_damage, mult, extra, killed ? ", KILLED" : "");
		}

		void Fire(Contact& a_contact, Clock::time_point a_now, float a_offsetMs)
		{
			a_contact.done = true;
			// several targets hit by the same swing count as a single Black Flash in the streak
			const bool sameSwing = g_lastFlash && Ms(a_now - *g_lastFlash) < 150.0f;
			if (!Settings::Get().streakEnabled) {
				g_streak = 1;
			} else if (!sameSwing || g_streak == 0) {
				++g_streak;
			}
			const int level = g_streak;
			g_lastFlash = a_now;

			const auto& st = Settings::Get();
			if (st.zoneEnabled) {
				g_zoneUntil = a_now + std::chrono::milliseconds(static_cast<long long>(st.zoneSeconds * 1000.0f));
			}
			if (st.debugLog) {
				logger::info("Timing: press at {:+.1f} ms relative to the impact", a_offsetMs);
			}
			if (st.debugTiming) {
				std::string name = "?";
				if (auto a = a_contact.target.get()) {
					name = a->GetName();
				}
				ShowDebug(std::format("BF OK {:+.0f}ms (#{}) | {}", a_offsetMs, level, name));
			}

			if (auto task = SKSE::GetTaskInterface()) {
				task->AddTask([h = a_contact.target, dmg = a_contact.damage, level]() { Execute(h, dmg, level); });
			}
		}

		void OnPlayerHitNPC(RE::Actor* a_target, float a_damage)
		{
			auto player = RE::PlayerCharacter::GetSingleton();
			if (!Settings::Get().enabled || !player || !a_target || a_target->IsDead()) {
				return;
			}
			const float damage = std::fabs(a_damage);
			// ignore damage-over-time ticks (cloaks, poisons, bleeding: ~0.1 per frame) that used to count as "hits"
			if (damage < 0.5f) {
				return;
			}

			const auto now = Clock::now();
			const auto state = player->AsActorState()->GetAttackState();
			const auto& st = Settings::Get();

			std::lock_guard lock(g_lock);

			const bool melee = !IsRangedState(state) &&
			                   (IsMeleeState(state) || (g_lastMeleeState && Ms(now - *g_lastMeleeState) <= 150.0f));
			if (st.debugLog || st.debugTiming) {
				logger::info("[timing] t={:.0f}ms IMPACT on {}: damage {:.1f} (attackState={}, melee={})",
					RelMs(now), a_target->GetName(), damage, static_cast<std::uint32_t>(state), melee);
			}
			if (!melee) {
				if (st.debugTiming) {
					ShowDebug(std::format("Impact ignored: not recognized as melee (attackState={}) | {}",
						static_cast<std::uint32_t>(state), a_target->GetName()));
				}
				return;
			}

			// a single contact per target every 250 ms (the same swing can apply damage more than once)
			if (auto it = g_lastContactByTarget.find(a_target->GetFormID());
				it != g_lastContactByTarget.end() && Ms(now - it->second) < 250.0f) {
				if (st.debugTiming) {
					logger::info("[timing] repeated impact on {} ({:.0f}ms after the previous one), ignored",
						a_target->GetName(), Ms(now - it->second));
				}
				return;
			}
			g_lastContactByTarget[a_target->GetFormID()] = now;

			PruneContacts(now);
			Contact contact{ a_target->GetHandle(), damage, now, false };

			// press BEFORE the impact: the most recent valid press inside the window.
			// (previously a spam press after a valid one erased the valid one — fixed)
			// a press counts once; other targets of the SAME swing (up to 50 ms later) still count
			const float before = st.windowBeforeMs * CurrentWindowScale(now);
			if (CooldownReady(now)) {
				for (auto it = g_presses.rbegin(); it != g_presses.rend(); ++it) {
					const float sincePress = Ms(now - it->time);
					if (sincePress > before) {
						break;
					}
					if (-sincePress > st.windowAfterMs * CurrentWindowScale(now)) {
						continue;  // the window ends before the impact and this press was too close to it
					}
					const bool usable = it->valid && (!it->usedAt || Ms(now - *it->usedAt) < 50.0f);
					if (usable) {
						Fire(contact, now, -sincePress);
						if (!it->usedAt) {
							it->usedAt = now;
						}
						return;
					}
				}
			}

			g_contacts.push_back(contact);
		}

		void OnAttackPressed(std::string_view a_event)
		{
			const auto now = Clock::now();
			const auto& st = Settings::Get();
			if (!st.enabled) {
				return;
			}

			std::lock_guard lock(g_lock);

			const float sincePrev = g_lastPress ? Ms(now - *g_lastPress) : -1.0f;
			const bool  valid = !g_lastPress || sincePrev >= st.antiSpamMs;
			g_lastPress = now;
			g_presses.push_back(Press{ now, valid, sincePrev, std::nullopt });
			if (g_presses.size() > 16) {
				g_presses.erase(g_presses.begin());
			}
			if (st.debugTiming) {
				logger::info("[timing] t={:.0f}ms PRESS '{}' {} ({}ms after the previous one)", RelMs(now), a_event,
					valid ? "valid" : "ANTI-SPAM", sincePrev < 0.0f ? -1 : static_cast<int>(sincePrev));
			}
			if (!valid) {
				return;
			}

			PruneContacts(now);
			const float window = st.windowAfterMs * CurrentWindowScale(now);
			for (auto& c : g_contacts) {
				const float sinceHit = Ms(now - c.time);
				if (!c.done && window >= 0.0f && sinceHit <= window && CooldownReady(now)) {
					Fire(c, now, sinceHit);
					if (!g_presses.back().usedAt) {
						g_presses.back().usedAt = now;
					}
				}
			}
		}

		class InputSink : public RE::BSTEventSink<RE::InputEvent*>
		{
		public:
			static InputSink* GetSingleton()
			{
				static InputSink singleton;
				return &singleton;
			}

			RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* a_event, RE::BSTEventSource<RE::InputEvent*>*) override
			{
				if (!a_event) {
					return RE::BSEventNotifyControl::kContinue;
				}
				auto userEvents = RE::UserEvents::GetSingleton();
				if (!userEvents) {
					return RE::BSEventNotifyControl::kContinue;
				}
				auto       ui = RE::UI::GetSingleton();
				const bool paused = ui && ui->GameIsPaused();

				for (auto e = *a_event; e; e = e->next) {
					if (e->GetEventType() != RE::INPUT_EVENT_TYPE::kButton) {
						continue;
					}
					auto button = e->AsButtonEvent();
					// IsDown = only the first frame of the press (holding or releasing does not count)
					if (!button || !button->IsDown()) {
						continue;
					}
					const auto& name = button->QUserEvent();
					if (name == userEvents->rightAttack || name == userEvents->leftAttack) {
						if (paused) {
							if (Settings::Get().debugTiming) {
								logger::info("[timing] press '{}' ignored: game paused/menu open", name.c_str());
							}
							break;
						}
						OnAttackPressed(name.c_str());
						break;
					}
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		// re-reads the MCM values when the pause menu (Journal Menu, where the MCM lives) closes
		class MenuSink : public RE::BSTEventSink<RE::MenuOpenCloseEvent>
		{
		public:
			static MenuSink* GetSingleton()
			{
				static MenuSink singleton;
				return &singleton;
			}

			RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent* a_event, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
			{
				if (a_event && !a_event->opening && a_event->menuName == RE::JournalMenu::MENU_NAME) {
					if (Settings::Get().LoadMCM()) {
						const auto& st = Settings::Get();
						logger::info("MCM: enabled {}, window -{}ms/+{}ms", st.enabled, st.windowBeforeMs, st.windowAfterMs);
						if (!st.enabled) {
							// turned off: drop pending hits and the streak, and release frozen enemies
							{
								std::lock_guard lock(g_lock);
								g_contacts.clear();
								g_presses.clear();
								g_streak = 0;
							}
							UnfreezeAll(false);
						}
					}
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		bool IsFrozenActor(RE::Actor* a_actor)
		{
			return a_actor && g_frozenCount.load(std::memory_order_relaxed) > 0 && IsFrozen(a_actor->GetFormID());
		}

		// a frozen enemy must not hurt anyone: undo damage whose attacker is frozen
		// (an attack that was already in flight when the Black Flash landed)
		void UndoDamageFromFrozen(RE::Actor* a_victim, RE::Actor* a_attacker, float a_damage)
		{
			if (!a_victim || a_victim == a_attacker || !IsFrozenActor(a_attacker) || a_victim->IsDead()) {
				return;
			}
			const float amount = std::fabs(a_damage);
			if (amount <= 0.0f) {
				return;
			}
			a_victim->AsActorValueOwner()->RestoreActorValue(RE::ActorValue::kHealth, amount);
			logger::info("Blocked {:.1f} damage from frozen {} to {}", amount, a_attacker->GetName(), a_victim->GetName());
		}

		struct HandleHealthDamageHook
		{
			static void thunk(RE::Character* a_this, RE::Actor* a_attacker, float a_damage)
			{
				func(a_this, a_attacker, a_damage);
				UndoDamageFromFrozen(a_this, a_attacker, a_damage);
				if (a_attacker && a_attacker->IsPlayerRef() && a_this && !a_this->IsPlayerRef()) {
					OnPlayerHitNPC(a_this, a_damage);
				}
			}
			static inline REL::Relocation<decltype(thunk)> func;
		};

		struct HandleHealthDamagePlayerHook
		{
			static void thunk(RE::PlayerCharacter* a_this, RE::Actor* a_attacker, float a_damage)
			{
				func(a_this, a_attacker, a_damage);
				UndoDamageFromFrozen(a_this, a_attacker, a_damage);
			}
			static inline REL::Relocation<decltype(thunk)> func;
		};

		// a frozen actor's whole update is skipped: no AI, movement, attacks, casting or timers
		// advance while it is frozen (the animation hook below only froze the visuals)
		// stops a frozen actor's physics capsule from sliding with its last velocity
		void StopCapsule(RE::Character* a_actor)
		{
			if (auto controller = a_actor->GetCharController()) {
				const RE::hkVector4 zero(0.0f, 0.0f, 0.0f, 0.0f);
				controller->SetLinearVelocityImpl(zero);
			}
		}

		// a frozen actor still runs its update (so its body and physics capsule stay in sync and it
		// does not teleport when released), but with almost no time passing: its AI, movement,
		// attacks, casting and timers practically stop
		struct UpdateNPCHook
		{
			static void thunk(RE::Character* a_this, float a_delta)
			{
				if (IsFrozenActor(a_this) && !a_this->IsDead()) {
					func(a_this, 0.0001f);
					StopCapsule(a_this);
					return;
				}
				func(a_this, a_delta);
			}
			static inline REL::Relocation<decltype(thunk)> func;
		};

		struct UpdateAnimationNPCHook
		{
			static void thunk(RE::Character* a_this, float a_delta)
			{
				if (g_frozenCount.load(std::memory_order_relaxed) > 0 && a_this && IsFrozen(a_this->GetFormID())) {
					a_delta = 0.0f;
				}
				func(a_this, a_delta);
			}
			static inline REL::Relocation<decltype(thunk)> func;
		};

		struct UpdateAnimationPlayerHook
		{
			static void thunk(RE::PlayerCharacter* a_this, float a_delta)
			{
				func(a_this, a_delta);

				if (a_this) {
					const auto state = a_this->AsActorState()->GetAttackState();
					std::lock_guard lock(g_lock);
					if (IsMeleeState(state)) {
						g_lastMeleeState = Clock::now();
					}
					// resolve impacts whose window has closed (so the debug shows up right away)
					if (!g_contacts.empty()) {
						PruneContacts(Clock::now());
					}
				}
				TickFrozen(a_delta);
				TickGore(a_delta);
			}
			static inline REL::Relocation<decltype(thunk)> func;
		};

		RE::TESEffectShader* FindBaseShader()
		{
			const auto& st = Settings::Get();
			if (!st.baseShader.empty()) {
				if (auto form = LookupFormString(st.baseShader)) {
					if (auto s = form->As<RE::TESEffectShader>()) {
						return s;
					}
				}
				logger::warn("sBaseShader '{}' not found, picking one automatically", st.baseShader);
			}

			auto dh = RE::TESDataHandler::GetSingleton();
			if (!dh) {
				return nullptr;
			}

			RE::TESEffectShader* best = nullptr;
			int                  bestScore = -1000;
			for (auto* s : dh->GetFormArray<RE::TESEffectShader>()) {
				if (!s) {
					continue;
				}
				auto&      d = s->data;
				const auto flags = RawFlags(d);
				const bool hasParticles = !s->particleShaderTexture.textureName.empty() &&
				                          !(flags & F(SFlags::kDisableParticleShader)) &&
				                          d.particleShaderFullParticleBirthRatio > 0.0f;
				if (!hasParticles) {
					continue;
				}
				int score = 0;
				if ((s->GetFormID() >> 24) == 0x00) score += 10;
				if (!s->fillTexture.textureName.empty() && !(flags & F(SFlags::kDisableTextureShader))) score += 3;
				if (flags & F(SFlags::kParticleAnimated)) score -= 2;
				if (flags & F(SFlags::kUseBloodGeometry)) score -= 5;
				if (d.addonModels) score -= 3;
				{
					std::string tex = std::string(s->fillTexture.textureName.c_str()) + "|" + s->particleShaderTexture.textureName.c_str();
					std::transform(tex.begin(), tex.end(), tex.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
					for (auto bad : { "frost", "ice", "shock", "blue", "light", "holy", "sun" }) { if (tex.find(bad) != std::string::npos) score -= 6; }
					for (auto good : { "smoke", "dark", "shadow", "fire", "blood", "red", "black", "grey", "gray" }) { if (tex.find(good) != std::string::npos) score += 2; }
				}
				if (score > bestScore) {
					bestScore = score;
					best = s;
				}
			}
			return best;
		}

		void BuildShader()
		{
			const auto& st = Settings::Get();

			if (!st.customShader.empty()) {
				if (auto form = LookupFormString(st.customShader)) {
					g_shader = form->As<RE::TESEffectShader>();
				}
				if (g_shader) {
					logger::info("Using custom shader {}", st.customShader);
					return;
				}
				logger::warn("sCustomShader '{}' not found, generating a shader", st.customShader);
			}

			auto base = FindBaseShader();
			if (!base) {
				logger::error("No base EffectShader found; particles disabled");
				return;
			}

			auto factory = RE::IFormFactory::GetConcreteFormFactoryByType<RE::TESEffectShader>();
			auto shader = factory ? factory->Create() : nullptr;
			if (!shader) {
				logger::error("Failed to create the EffectShader; particles disabled");
				return;
			}

			shader->data = base->data;
			shader->fillTexture.textureName = base->fillTexture.textureName;
			shader->particleShaderTexture.textureName = base->particleShaderTexture.textureName;
			shader->holesTexture.textureName = base->holesTexture.textureName;
			shader->data.addonModels = nullptr;
			shader->data.ambientSound = nullptr;

			auto& d = shader->data;

			constexpr int D3DBLEND_SRCALPHA = 5;
			constexpr int D3DBLEND_INVSRCALPHA = 6;
			constexpr int D3DBLENDOP_ADD = 1;
			d.membraneShaderSourceBlendMode = static_cast<RE::D3DBLEND>(D3DBLEND_SRCALPHA);
			d.membraneShaderDestBlendMode = static_cast<RE::D3DBLEND>(D3DBLEND_INVSRCALPHA);
			d.membraneShaderBlendOperation = static_cast<RE::D3DBLENDOP>(D3DBLENDOP_ADD);
			d.particleShaderSourceBlendMode = static_cast<RE::D3DBLEND>(D3DBLEND_SRCALPHA);
			d.particleShaderDestBlendMode = static_cast<RE::D3DBLEND>(D3DBLEND_INVSRCALPHA);
			d.particleShaderBlendOperation = static_cast<RE::D3DBLENDOP>(D3DBLENDOP_ADD);

			auto& flags = RawFlags(d);
			// the "Greyscale to ..." flags use a PALETTE texture (not copied) and made the game ignore our colors
			flags &= ~(F(SFlags::kGreyscaleToColor) | F(SFlags::kGreyscaleToAlpha) | F(SFlags::kParticleGreyscaleColor) | F(SFlags::kParticleGreyscaleAlpha));
			shader->membranePaletteTexture.textureName = "";
			shader->particlePaletteTexture.textureName = "";
			flags &= ~(F(SFlags::kDisableParticleShader) | F(SFlags::kEdgeColorSubtractive) | F(SFlags::kUseBloodGeometry));

			d.fillTextureEffectColorKey1 = ToColor(st.fillColor);
			d.fillTextureEffectColorKey2 = ToColor(st.fillColor);
			d.fillTextureEffectColorKey3 = ToColor(st.fillColor);
			d.edgeEffectColor = ToColor(st.edgeColor);
			d.edgeColor = ToColor(st.edgeColor);
			d.fillTextureEffectAlphaFadeInTime = 0.02f;
			d.fillTextureEffectFullAlphaTime = (std::max)(0.1f, st.effectSeconds - 0.4f);
			d.fillTextureEffectAlphaFadeOutTime = 0.4f;
			d.fillTextureEffectFullAlphaRatio = 0.85f;
			d.fillTextureEffectPersistentAlphaRatio = 0.6f;
			d.edgeEffectAlphaFadeInTime = 0.02f;
			d.edgeEffectFullAlphaTime = (std::max)(0.1f, st.effectSeconds - 0.4f);
			d.edgeEffectAlphaFadeOutTime = 0.4f;
			d.edgeEffectFullAlphaRatio = 1.0f;
			d.edgeEffectPersistentAlphaRatio = 0.8f;
			d.edgeEffectFallOff = 1.5f;

			d.colorKey1 = ToColor(st.particleColor1);
			d.colorKey2 = ToColor(st.particleColor2);
			d.colorKey3 = ToColor(st.particleColor3);
			d.colorKey1ColorAlpha = 1.0f;
			d.colorKey2ColorAlpha = 1.0f;
			d.colorKey3ColorAlpha = 0.0f;
			d.colorKey1ColorKeyTime = 0.0f;
			d.colorKey2ColorKeyTime = 0.35f;
			d.colorKey3ColorKeyTime = 1.0f;
			d.particleShaderParticleBirthRampUpTime = 0.0f;
			d.particleShaderFullParticleBirthTime = 0.25f;
			d.particleShaderParticleBirthRampDownTime = 0.5f;
			d.particleShaderFullParticleBirthRatio = 600.0f;
			d.particleShaderPersistantParticleCount = 60.0f;
			d.particleShaderParticleLifetime = 0.6f;
			d.particleShaderParticleLifetimeVariance = 0.3f;
			d.particleShaderInitialSpeedAlongNormal = 180.0f;
			d.particleShaderInitialSpeedAlongNormalVariance = 80.0f;
			d.particleShaderAccelerationAlongNormal = -150.0f;
			d.colorScale = (std::max)(1.0f, d.colorScale);

			g_shader = shader;
			logger::info("Black Flash shader created from {:08X} (fill='{}', particle='{}')", base->GetFormID(), shader->fillTexture.textureName.c_str(), shader->particleShaderTexture.textureName.c_str());
		}
	}

	bool InstallHooks()
	{
		if (REL::Module::IsVR()) {
			logger::error("Skyrim VR is not supported by this plugin");
			return false;
		}

		REL::Relocation<std::uintptr_t> vtblNPC{ RE::VTABLE_Character[0] };
		REL::Relocation<std::uintptr_t> vtblPC{ RE::VTABLE_PlayerCharacter[0] };

		HandleHealthDamageHook::func = vtblNPC.write_vfunc(0x104, HandleHealthDamageHook::thunk);
		HandleHealthDamagePlayerHook::func = vtblPC.write_vfunc(0x104, HandleHealthDamagePlayerHook::thunk);
		UpdateNPCHook::func = vtblNPC.write_vfunc(0xAD, UpdateNPCHook::thunk);
		UpdateAnimationNPCHook::func = vtblNPC.write_vfunc(0x7D, UpdateAnimationNPCHook::thunk);
		UpdateAnimationPlayerHook::func = vtblPC.write_vfunc(0x7D, UpdateAnimationPlayerHook::thunk);

		logger::info("Hooks installed");
		return true;
	}

	void RegisterInputSink()
	{
		if (auto input = RE::BSInputDeviceManager::GetSingleton()) {
			input->AddEventSink(InputSink::GetSingleton());
			logger::info("Input sink registered");
		}
	}

	void OnDataLoaded()
	{
		BuildShader();

		if (auto ui = RE::UI::GetSingleton()) {
			ui->AddEventSink<RE::MenuOpenCloseEvent>(MenuSink::GetSingleton());
		}

		if (auto dh = RE::TESDataHandler::GetSingleton()) {
			g_artDecapSpray = dh->LookupForm<RE::BGSArtObject>(0x0A6EF5, "Skyrim.esm");
			g_artBigSpray = dh->LookupForm<RE::BGSArtObject>(0x0F3A8A, "Skyrim.esm");
			g_ipdsSpray = dh->LookupForm<RE::BGSImpactDataSet>(0x01F82A, "Skyrim.esm");
			g_explDecals = dh->LookupForm<RE::BGSExplosion>(0x0F3A8C, "Skyrim.esm");
			if (g_explDecals && g_explDecals->data.damage > 0.0f) {
				g_explDecals = nullptr;  // safety: never use an explosion that deals damage
			}
		}
		logger::info("Blood: decap={} spray={} impact={} decals={}", g_artDecapSpray != nullptr, g_artBigSpray != nullptr, g_ipdsSpray != nullptr, g_explDecals != nullptr);

		const auto& st = Settings::Get();
		if (!st.sound.empty()) {
			if (auto form = LookupFormString(st.sound)) {
				g_soundID = form->GetFormID();
			} else {
				logger::warn("sSound '{}' not found", st.sound);
			}
		}
	}

	void OnSaveGame()
	{
		UnfreezeAll(true);
	}

	void OnLoadGame()
	{
		{
			std::lock_guard lock(g_frozenLock);
			g_frozen.clear();
			g_frozenCount.store(0);
		}
		std::lock_guard lock(g_lock);
		g_contacts.clear();
		g_lastPress.reset();
		g_lastFlash.reset();
		g_zoneUntil.reset();
		g_lastMeleeState.reset();
		g_lastContactByTarget.clear();
		g_presses.clear();
		g_streak = 0;
		{
			std::lock_guard goreLock(g_goreLock);
			g_gore.clear();
		}
	}
}

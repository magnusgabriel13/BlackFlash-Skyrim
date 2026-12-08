#pragma once

// Settings read from Data/SKSE/Plugins/BlackFlash.ini (and the MCM settings file)
struct Settings
{
	// --- General ---
	bool enabled = true;  // master switch (MCM toggle)

	// --- Timing ---
	float windowBeforeMs = 50.0f;  // accept the press up to X ms BEFORE the hit connects
	float windowAfterMs = 50.0f;   // accept the press up to X ms AFTER the hit connects
	float antiSpamMs = 200.0f;     // a press only counts if there was no other press in the previous X ms
	float cooldownSec = 0.0f;      // minimum time between two Black Flashes

	// --- Hit effect ---
	float damageMultiplier = 4.0f;  // total damage = normal damage * multiplier
	float freezeSeconds = 2.0f;     // how long the enemy stays frozen
	bool  pauseAI = true;           // also disables the enemy's AI while frozen
	bool  allowBash = false;        // do shield/bash hits count?

	// --- Visuals / sound ---
	bool        useEffectShader = true;
	float       effectSeconds = 2.0f;
	bool        playerAura = true;     // the player also gives off black/red energy for a moment
	float       playerAuraSeconds = 0.6f;
	std::string baseShader;            // "Plugin.esp|0x000ABC" to pick the base shader; empty = automatic
	std::string customShader;          // "Plugin.esp|0x000ABC" to use a ready-made shader (no recoloring)
	std::uint32_t fillColor = 0x000000;
	std::uint32_t edgeColor = 0xC00000;
	std::uint32_t particleColor1 = 0x000000;
	std::uint32_t particleColor2 = 0xD00010;
	std::uint32_t particleColor3 = 0x100000;
	float       cameraShakeStrength = 0.6f;
	float       cameraShakeSeconds = 0.35f;
	bool        showNotification = true;
	std::string notificationText = "Black Flash!";
	std::string sound;                 // "Plugin.esp|0x000ABC" (Sound Descriptor), optional

	// --- Streak (consecutive Black Flashes) ---
	bool        streakEnabled = true;
	float       streakDamageFactor = 2.0f;  // each consecutive Black Flash multiplies the damage by this (4x, 8x, 16x...)
	std::string streakText = "{n} CONSECUTIVE BLACK FLASHES!!!";

	// --- Death by Black Flash ---
	bool  goreOnKill = true;            // decapitates, tears off arms and legs and sprays blood
	float goreBloodSeconds = 6.0f;
	float headLaunchSpeed = 8.0f;       // speed of the flying severed head (0 = not launched)
	bool  creatureExplode = true;       // creatures (non-humanoids) explode in blood and the body vanishes (except dragons)
	bool  creatureLootToPlayer = false; // loot of a vanished creature: false = dropped on the ground, true = given to the player

	// --- "The Zone" (optional, like in the anime) ---
	bool  zoneEnabled = false;
	float zoneSeconds = 10.0f;
	float zoneWindowMultiplier = 1.5f;

	// --- Debug (local builds only: xmake f --bf_debug=y) ---
#ifdef BF_DEBUG
	bool debugLog = false;
	bool debugTiming = false;  // shows each impact on the HUD with the closest press (ms) + the rejection reason
#else
	static constexpr bool debugLog = false;
	static constexpr bool debugTiming = false;
#endif

	static Settings& Get()
	{
		static Settings s;
		return s;
	}

	void Load();
	bool LoadMCM();  // re-reads only the MCM file (when the menu closes)

private:
	bool LoadFile(const char* path);
	void Clamp();
};

#include "PCH.h"
#include "Settings.h"

namespace
{
	std::string Trim(std::string s)
	{
		const auto notSpace = [](unsigned char c) { return !std::isspace(c); };
		s.erase(s.begin(), std::find_if(s.begin(), s.end(), notSpace));
		s.erase(std::find_if(s.rbegin(), s.rend(), notSpace).base(), s.end());
		return s;
	}

	std::string Lower(std::string s)
	{
		std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return s;
	}

	bool ToBool(const std::string& v)
	{
		const auto l = Lower(v);
		return l == "1" || l == "true" || l == "yes" || l == "sim" || l == "on";
	}

	float ToFloat(const std::string& v, float def)
	{
		try {
			return std::stof(v);
		} catch (...) {
			return def;
		}
	}

	std::uint32_t ToColor(const std::string& v, std::uint32_t def)
	{
		try {
			auto s = v;
			if (!s.empty() && s[0] == '#') {
				s = s.substr(1);
			}
			return static_cast<std::uint32_t>(std::stoul(s, nullptr, 16)) & 0xFFFFFF;
		} catch (...) {
			return def;
		}
	}
}

bool Settings::LoadFile(const char* path)
{
	std::ifstream file(path);
	if (!file.is_open()) {
		return false;
	}

	std::string line;
	while (std::getline(file, line)) {
		line = Trim(line);
		if (line.empty() || line[0] == ';' || line[0] == '#' || line[0] == '[') {
			continue;
		}
		const auto eq = line.find('=');
		if (eq == std::string::npos) {
			continue;
		}
		const auto key = Lower(Trim(line.substr(0, eq)));
		auto value = line.substr(eq + 1);
		// strip a trailing comment
		if (const auto c = value.find(';'); c != std::string::npos) {
			value = value.substr(0, c);
		}
		value = Trim(value);

		if (key == "benabled") enabled = ToBool(value);
		else if (key == "fwindowbeforems") windowBeforeMs = ToFloat(value, windowBeforeMs);
		else if (key == "fwindowafterms") windowAfterMs = ToFloat(value, windowAfterMs);
		else if (key == "fantispamms") antiSpamMs = ToFloat(value, antiSpamMs);
		else if (key == "fcooldown") cooldownSec = ToFloat(value, cooldownSec);
		else if (key == "fdamagemultiplier") damageMultiplier = ToFloat(value, damageMultiplier);
		else if (key == "ffreezeseconds") freezeSeconds = ToFloat(value, freezeSeconds);
		else if (key == "bpauseai") pauseAI = ToBool(value);
		else if (key == "ballowbash") allowBash = ToBool(value);
		else if (key == "beffectshader") useEffectShader = ToBool(value);
		else if (key == "feffectseconds") effectSeconds = ToFloat(value, effectSeconds);
		else if (key == "bplayeraura") playerAura = ToBool(value);
		else if (key == "fplayerauraseconds") playerAuraSeconds = ToFloat(value, playerAuraSeconds);
		else if (key == "sbaseshader") baseShader = value;
		else if (key == "scustomshader") customShader = value;
		else if (key == "sfillcolor") fillColor = ToColor(value, fillColor);
		else if (key == "sedgecolor") edgeColor = ToColor(value, edgeColor);
		else if (key == "sparticlecolor1") particleColor1 = ToColor(value, particleColor1);
		else if (key == "sparticlecolor2") particleColor2 = ToColor(value, particleColor2);
		else if (key == "sparticlecolor3") particleColor3 = ToColor(value, particleColor3);
		else if (key == "fcamerashakestrength") cameraShakeStrength = ToFloat(value, cameraShakeStrength);
		else if (key == "fcamerashakeseconds") cameraShakeSeconds = ToFloat(value, cameraShakeSeconds);
		else if (key == "bshownotification") showNotification = ToBool(value);
		else if (key == "snotificationtext") notificationText = value;
		else if (key == "ssound") sound = value;
		else if (key == "bstreak") streakEnabled = ToBool(value);
		else if (key == "fstreakdamagefactor") streakDamageFactor = ToFloat(value, streakDamageFactor);
		else if (key == "sstreaktext") streakText = value;
		else if (key == "bgoreonkill") goreOnKill = ToBool(value);
		else if (key == "fgorebloodseconds") goreBloodSeconds = ToFloat(value, goreBloodSeconds);
		else if (key == "fheadlaunchspeed") headLaunchSpeed = ToFloat(value, headLaunchSpeed);
		else if (key == "bcreatureexplode") creatureExplode = ToBool(value);
		else if (key == "bcreatureloottoplayer") creatureLootToPlayer = ToBool(value);
		else if (key == "bzone") zoneEnabled = ToBool(value);
		else if (key == "fzoneseconds") zoneSeconds = ToFloat(value, zoneSeconds);
		else if (key == "fzonewindowmultiplier") zoneWindowMultiplier = ToFloat(value, zoneWindowMultiplier);
#ifdef BF_DEBUG
		else if (key == "bdebuglog") debugLog = ToBool(value);
		else if (key == "bdebugtiming") debugTiming = ToBool(value);
#endif
	}
	return true;
}

void Settings::Clamp()
{
	windowBeforeMs = (std::max)(0.0f, windowBeforeMs);
	// negative fWindowAfterMs = the window ends BEFORE the impact (e.g. -125/-25)
	windowAfterMs = (std::max)(-windowBeforeMs, windowAfterMs);
	damageMultiplier = (std::max)(1.0f, damageMultiplier);
	freezeSeconds = (std::max)(0.0f, freezeSeconds);
}

// values saved by the MCM (MCM Helper) override the ones in BlackFlash.ini
bool Settings::LoadMCM()
{
	const bool found = LoadFile("Data/MCM/Settings/BlackFlash.ini");
	Clamp();
	return found;
}

void Settings::Load()
{
	constexpr auto path = "Data/SKSE/Plugins/BlackFlash.ini";
	if (!LoadFile(path)) {
		logger::warn("{} not found, using default values", path);
	}
	if (LoadMCM()) {
		logger::info("MCM values applied");
	}
	Clamp();

	logger::info("Config: enabled {}, window -{}ms/+{}ms, antiSpam {}ms, damage x{}, freeze {}s, pauseAI {}",
		enabled, windowBeforeMs, windowAfterMs, antiSpamMs, damageMultiplier, freezeSeconds, pauseAI);
}

#pragma once

// Configuração lida de Data/SKSE/Plugins/BlackFlash.ini
struct Settings
{
	// --- Timing ---
	float windowBeforeMs = 50.0f;  // aceita o clique até X ms ANTES do golpe conectar
	float windowAfterMs = 50.0f; // aceita o clique até X ms DEPOIS do golpe conectar
	float antiSpamMs = 200.0f;     // um clique só vale se não houve outro clique nos X ms anteriores
	float cooldownSec = 0.0f;      // tempo mínimo entre dois Black Flashes

	// --- Efeito do golpe ---
	float damageMultiplier = 4.0f;  // dano total = dano normal * multiplicador
	float freezeSeconds = 2.0f;     // tempo que o inimigo fica congelado
	bool  pauseAI = true;           // também desliga a IA do inimigo durante o congelamento
	bool  allowBash = false;        // golpes de escudo/bash contam?

	// --- Visual / som ---
	bool        useEffectShader = true;
	float       effectSeconds = 2.0f;
	bool        playerAura = true;     // jogador também solta energia preta/vermelha por um instante
	float       playerAuraSeconds = 0.6f;
	std::string baseShader;            // "Plugin.esp|0x000ABC" para escolher o shader base; vazio = automático
	std::string customShader;          // "Plugin.esp|0x000ABC" para usar um shader pronto (sem recolorir)
	std::uint32_t fillColor = 0x000000;
	std::uint32_t edgeColor = 0xC00000;
	std::uint32_t particleColor1 = 0x000000;
	std::uint32_t particleColor2 = 0xD00010;
	std::uint32_t particleColor3 = 0x100000;
	float       cameraShakeStrength = 0.6f;
	float       cameraShakeSeconds = 0.35f;
	bool        showNotification = true;
	std::string notificationText = "Black Flash!";
	std::string sound;                 // "Plugin.esp|0x000ABC" (Sound Descriptor) opcional

	// --- Sequência (Black Flashes consecutivos) ---
	bool        streakEnabled = true;
	float       streakDamageFactor = 2.0f;  // cada Black Flash seguido multiplica o dano por isto (4x, 8x, 16x...)
	std::string streakText = "{n} CONSECUTIVE BLACK FLASHES!!!";

	// --- Morte pelo Black Flash ---
	bool  goreOnKill = true;         // decapita, arranca braços e pernas e espirra sangue
	float goreBloodSeconds = 6.0f;
	float headLaunchSpeed = 8.0f;        // velocidade da cabeça decapitada voando (0 = não arremessa)
	bool  creatureExplode = true;       // criatura (não humanoide) explode em sangue e o corpo some (exceto dragões)
	bool  creatureLootToPlayer = false; // loot da criatura que sumiu: false = cai no chão, true = vai para o jogador

	// --- "The Zone" (opcional, como no anime) ---
	bool  zoneEnabled = false;
	float zoneSeconds = 10.0f;
	float zoneWindowMultiplier = 1.5f;

	// --- Debug (só em builds locais: xmake f --bf_debug=y) ---
#ifdef BF_DEBUG
	bool debugLog = false;
	bool debugTiming = false;  // mostra no HUD cada impacto e o clique mais próximo (ms) + motivo de recusa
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
	bool LoadMCM();  // relê só o arquivo do MCM (ao fechar o menu)

private:
	bool LoadFile(const char* path);
	void Clamp();
};

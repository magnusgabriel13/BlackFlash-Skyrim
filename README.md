![Black Flash for Skyrim](docs/banner.png)

# Black Flash — SKSE plugin for Skyrim SE/AE

**English summary:** a Jujutsu Kaisen-style *Black Flash* for melee combat. Press attack again within a tight timing window around the moment your hit lands and the strike becomes a Black Flash: 4x damage, the enemy freezes in place, black-and-red energy bursts out, the camera shakes and thunder cracks. Chain them for 8x, 16x, 32x… ("2 CONSECUTIVE BLACK FLASHES!!!"). Killing a humanoid with a Black Flash decapitates and dismembers it in a shower of blood; creatures explode in blood. The timing window can be tuned in-game through MCM (SkyUI + MCM Helper); everything else is in `SKSE/Plugins/BlackFlash.ini`. Requires SKSE64 and Address Library for SKSE Plugins (SkyUI + MCM Helper optional, for the MCM). SE and AE are supported; VR is not.

---

## O que o mod faz

- **Black Flash:** no combate corpo a corpo, clique de ataque de novo dentro de uma janela curta em volta do momento em que o golpe acerta. O golpe vira um Black Flash:
  - dano 4x;
  - o inimigo fica congelado por 2 s (animação e IA pausadas);
  - energia preta e vermelha no inimigo e uma aura rápida no jogador;
  - tremor de câmera, aviso "Black Flash!" e som de trovão.
- **Sequência:** cada Black Flash seguido dobra o dano (4x, 8x, 16x, 32x...) e mostra "N CONSECUTIVE BLACK FLASHES!!!". Um golpe que acerta sem Black Flash zera a sequência.
- **Morte pelo Black Flash:**
  - **Humanoides:** a cabeça é decapitada e arremessada longe, braços e pernas são arrancados e jorra sangue dos cortes, com manchas no chão.
  - **Criaturas:** explodem em sangue e o corpo some. O loot cai no chão, ou vai para o jogador se você configurar. Dragões ficam inteiros, para você poder absorver a alma.
- **Menu MCM:** ajuste a janela antes e depois do impacto direto no jogo.

## Requisitos

- Skyrim Special Edition ou Anniversary Edition (1.5.97 até 1.6.x). **Não funciona no VR.**
- [SKSE64](https://skse.silverlock.org/) na versão do seu jogo.
- [Address Library for SKSE Plugins](https://www.nexusmods.com/skyrimspecialedition/mods/32444).
- Opcional, para o menu MCM: [SkyUI](https://www.nexusmods.com/skyrimspecialedition/mods/12604) e [MCM Helper](https://www.nexusmods.com/skyrimspecialedition/mods/53000). Sem eles o mod funciona normalmente, só que configurado pelo `.ini`.

## Instalação

- **Mod Organizer 2 / Vortex:** instale o zip como qualquer outro mod e ative, incluindo o `BlackFlash.esp`. Ele tem a flag ESL, então não ocupa espaço na load order, e só serve para o menu MCM.
- **Manual:** copie `SKSE`, `MCM` e `BlackFlash.esp` para dentro de `Data` do jogo e ative o `BlackFlash.esp`.

Para conferir se carregou, abra `Documentos\My Games\Skyrim Special Edition\SKSE\BlackFlash.log`. Ele deve conter "Black Flash carregado".

## Configuração

**No jogo (MCM):** Menu de pausa → Mod Configuration → Black Flash. Lá dá para ajustar a janela antes e depois do impacto. Vale assim que o menu fecha, e os valores do MCM têm prioridade sobre o `.ini`.

**No `SKSE/Plugins/BlackFlash.ini`:** todas as opções abaixo. O arquivo é lido quando o jogo abre, então reinicie o jogo depois de editar.

| Opção | Padrão | O que faz |
|---|---|---|
| `fWindowBeforeMs` | 50 | Até quantos ms **antes** do impacto o clique vale |
| `fWindowAfterMs` | 50 | Até quantos ms **depois** do impacto o clique vale. Se for negativo, a janela termina antes do impacto (ex.: 125 / -25) |
| `fAntiSpamMs` | 200 | O clique só vale se o anterior foi há pelo menos X ms |
| `fCooldown` | 0 | Segundos mínimos entre dois Black Flashes |
| `fDamageMultiplier` | 4.0 | Multiplicador de dano do 1º Black Flash |
| `fFreezeSeconds` | 2.0 | Tempo que o inimigo fica congelado |
| `bPauseAI` | 1 | Também pausa a IA do inimigo durante o congelamento |
| `bAllowBash` | 0 | Golpes de escudo/bash contam |
| `bEffectShader`, `fEffectSeconds` | 1, 2.0 | Efeito preto e vermelho no inimigo |
| `bPlayerAura`, `fPlayerAuraSeconds` | 1, 0.6 | Aura rápida no jogador |
| `sFillColor`, `sEdgeColor`, `sParticleColor1..3` | preto/vermelho | Cores em RRGGBB |
| `sBaseShader`, `sCustomShader` | vazio | `Plugin.esp\|0xFormID` para escolher outro EffectShader |
| `fCameraShakeStrength`, `fCameraShakeSeconds` | 0.6, 0.35 | Tremor de câmera |
| `bShowNotification`, `sNotificationText` | 1, "Black Flash!" | Aviso na tela |
| `sSound` | `Skyrim.esm\|0x044F5C` | Som no impacto (Sound Descriptor). Alternativas: `0x0AE765`, `0x10F1F1`, `0x03F20D`, `0x0A0F52` |
| `bStreak`, `fStreakDamageFactor` | 1, 2.0 | Sequência e fator multiplicado a cada Black Flash seguido |
| `sStreakText` | `{n} CONSECUTIVE BLACK FLASHES!!!` | Texto a partir do 2º seguido (`{n}` = número) |
| `bGoreOnKill`, `fGoreBloodSeconds` | 1, 6 | Gore quando o Black Flash mata |
| `fHeadLaunchSpeed` | 8 | Força da cabeça voando (0 = não arremessa) |
| `bCreatureExplode` | 1 | Criaturas explodem em sangue e o corpo some (exceto dragões) |
| `bCreatureLootToPlayer` | 0 | 0 = o loot cai no chão; 1 = vai para o jogador |
| `bZone`, `fZoneSeconds`, `fZoneWindowMultiplier` | 0, 10, 1.5 | "The Zone": depois de um Black Flash, a janela fica maior por um tempo |

## Limitações conhecidas

- **Só a cabeça voa como objeto solto.** Braços e pernas são removidos, mas não saem voando, porque o Skyrim só expõe a decapitação para plugins.
- **O corpo invisível de uma criatura explodida pode reaparecer** se você sair da área e voltar, ou carregar um save (já sem loot).
- Inimigos essenciais não morrem, então não são desmembrados.
- O dano extra é aplicado como dano direto. Em alguns casos o jogo pode não atribuir a morte ao jogador, o que importa para crimes e estatísticas.
- Só golpes corpo a corpo contam. Arcos, magias e dano contínuo (venenos, capas) não geram Black Flash.

## Como compilar

Requisitos: Visual Studio 2022 (ou Build Tools) com C++, Git e [xmake](https://xmake.io).

```powershell
git clone --recursive https://github.com/magnusgabriel13/BlackFlash-Skyrim.git
cd BlackFlash-Skyrim
xmake f -m releasedbg -y
xmake -y
```

A DLL sai em `dist/SKSE/Plugins/BlackFlash.dll`. O `BlackFlash.esp` (quest do MCM, sem Creation Kit) é gerado por `tools/make_esp.ps1`, e a configuração do MCM fica em `dist/MCM/Config/BlackFlash`.

### Desenvolvimento: ferramentas de debug

A versão distribuída não inclui o debug. Para compilar uma versão local com a ferramenta de timing:

```powershell
xmake f -m releasedbg --bf_debug=y -y
xmake -y
```

Depois, no `BlackFlash.ini`, use `bDebugTiming = 1` (mostra na tela, para cada golpe, o clique mais próximo em ms e o motivo se foi recusado) e/ou `bDebugLog = 1` (log detalhado). Para voltar à versão normal, use `xmake f --bf_debug=n -y` e depois `xmake -y`.

O plugin usa o [CommonLibSSE-NG](https://github.com/alandtse/CommonLibSSE-NG), incluído como submódulo.

## Licença

GPL-3.0 (veja `LICENSE`). Inspirado no Black Flash de *Jujutsu Kaisen*. O mod não usa nenhum asset do anime: os efeitos, sons e sangue são todos do Skyrim original.

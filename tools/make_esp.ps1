# Gera BlackFlash.esp (flag ESL): uma quest "Start Game Enabled" com o script MCM_ConfigBase
# (do MCM Helper) e a propriedade ModName = "BlackFlash". Nao precisa de Creation Kit nem de compilador Papyrus.
param([string]$Out = "BlackFlash.esp")

$enc = [Text.Encoding]::ASCII
function ZStr([string]$s) { $enc.GetBytes($s) + [byte]0 }
function WStr([string]$s) { $b = $enc.GetBytes($s); [BitConverter]::GetBytes([uint16]$b.Length) + $b }
function Sub([string]$type, [byte[]]$data) { $enc.GetBytes($type) + [BitConverter]::GetBytes([uint16]$data.Length) + $data }
function Rec([string]$type, [uint32]$flags, [uint32]$formId, [byte[]]$data) {
    $enc.GetBytes($type) + [BitConverter]::GetBytes([uint32]$data.Length) + [BitConverter]::GetBytes($flags) +
    [BitConverter]::GetBytes($formId) + [BitConverter]::GetBytes([uint32]0) + [BitConverter]::GetBytes([uint16]0x2C) +
    [BitConverter]::GetBytes([uint16]0) + $data
}

# --- QUST ---
$vmad = [BitConverter]::GetBytes([int16]5) + [BitConverter]::GetBytes([int16]2) + [BitConverter]::GetBytes([uint16]1) +
        (WStr "MCM_ConfigBase") + [byte]0 + [BitConverter]::GetBytes([uint16]1) +
        (WStr "ModName") + [byte]2 + [byte]1 + (WStr "BlackFlash") +
        [byte]2 + [BitConverter]::GetBytes([uint16]0) + [BitConverter]::GetBytes([uint16]0) + [BitConverter]::GetBytes([uint16]0)
$dnam = [byte[]](0x01, 0x00, 0x00, 0xFF, 0, 0, 0, 0, 0, 0, 0, 0)  # flags: Start Game Enabled
$qustData = (Sub "EDID" (ZStr "BlackFlashMCMQuest")) + (Sub "VMAD" $vmad) + (Sub "FULL" (ZStr "Black Flash")) +
            (Sub "DNAM" $dnam) + (Sub "NEXT" ([byte[]]@()))
$qust = Rec "QUST" 0 0x01000800 $qustData
$grup = $enc.GetBytes("GRUP") + [BitConverter]::GetBytes([uint32](24 + $qust.Length)) + $enc.GetBytes("QUST") +
        [BitConverter]::GetBytes([uint32]0) + [BitConverter]::GetBytes([uint32]0) + [BitConverter]::GetBytes([uint32]0) + $qust

# --- TES4 (ESL) ---
$hedr = [BitConverter]::GetBytes([single]1.71) + [BitConverter]::GetBytes([uint32]2) + [BitConverter]::GetBytes([uint32]0x801)
$tesData = (Sub "HEDR" $hedr) + (Sub "CNAM" (ZStr "Magnus")) +
           (Sub "SNAM" (ZStr "MCM do Black Flash. Requer SkyUI e MCM Helper.")) +
           (Sub "MAST" (ZStr "Skyrim.esm")) + (Sub "DATA" ([byte[]](0, 0, 0, 0, 0, 0, 0, 0)))
$tes4 = Rec "TES4" 0x200 0 $tesData

[IO.File]::WriteAllBytes($Out, [byte[]]($tes4 + $grup))


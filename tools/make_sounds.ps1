# Makes AVIator\sounds\*.wav with the English voice that comes with Windows, then gives them a headset sound (make_sounds.py).
# Any of them can be replaced by a recording of your own: wav, 16 bit, mono, 8 to 48 kHz, up to 4 s.
# Makes only those that are missing. -All makes every one again, over yours too.
param([switch]$All)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Speech
$raw = Join-Path $env:TEMP 'aviator-voice'; New-Item -ItemType Directory -Force $raw | Out-Null; Remove-Item "$raw\*.wav"
$out = Join-Path (Split-Path $PSScriptRoot) 'sounds'; New-Item -ItemType Directory -Force $out | Out-Null
$s = New-Object System.Speech.Synthesis.SpeechSynthesizer
$s.SelectVoiceByHints([System.Speech.Synthesis.VoiceGender]::Female, [System.Speech.Synthesis.VoiceAge]::Adult, 0, [Globalization.CultureInfo]'en-US')
if ($s.Voice.Culture.TwoLetterISOLanguageName -ne 'en') { throw 'no English voice installed' }
$f = New-Object System.Speech.AudioFormat.SpeechAudioFormatInfo(22050, 'Sixteen', 'Mono')
$say = [ordered]@{
    check_height = 'Check height.'
    pull_up = 'Pull up!'; engine_failure = 'Engine failure!'; tail_rotor = 'Tail rotor failure!'; main_rotor = 'Main rotor failure!'; low_rotor = 'Low rotor!'; vortex_ring = 'Vortex ring!'
    obstacle = 'Obstacle ahead!'; sink_rate = 'Sink rate!'; bank_angle = 'Bank angle!'; left_pedal = 'Left pedal!'; overspeed = 'Over speed!'
    engine_fire = 'Engine fire!'; fuel_out = 'Out of fuel!'; bird_strike = 'Bird strike!'; gearbox = 'Gearbox failure.'; rotor_damage = 'Rotor damage.'; hydraulics = 'Hydraulic failure.'
    engine_hot = 'Engine hot.'; low_power = 'Low power.'; fuel_leak = 'Fuel leak.'; fuel_low = 'Fuel low.'; pedals_stuck = 'Pedals stuck.'; ice = 'Ice on the rotor.'
    h200 = 'Two hundred.'; h100 = 'One hundred.'; h50 = 'Fifty.'; h30 = 'Thirty.'; h20 = 'Twenty.'; h10 = 'Ten.'; h5 = 'Five.'; h3 = 'Three.'; h2 = 'Two.'; h1 = 'One.'
    turn_left = 'Turn left.'; turn_right = 'Turn right.'; slow_down = 'Slow down.'; descend = 'Descend.'; hold_height = 'Hold height.'; climb = 'Climb.'; on_path = 'On path.'
    forward = 'Forward.'; back = 'Back.'; left = 'Left.'; right = 'Right.'; stop_drift = 'Stop drift.'; over_spot = 'Over the spot. Descend.'; ease_down = 'Ease down.'
    spot_water = 'Caution. The spot is water.'; spot_uneven = 'Caution. The spot is uneven.'
    perfect_landing = 'Perfect landing.'; good_landing = 'Good landing.'; rough_landing = 'Rough landing.'; hard_landing = 'Hard landing!'
    ar_lower = 'Lower collective!'; ar_nose_up = 'Nose up.'; ar_nose_down = 'Nose down.'; ar_flare = 'Flare! Flare!'; ar_level = 'Level.'; ar_pull = 'Pull! Pull!'
    auto_hover = 'Auto hover.'; hover_off = 'Hover off.'
    tcas_climb = 'Climb! Climb!'; tcas_descend = 'Descend! Descend!'; tcas_climb_now = 'Climb! Climb now!'; tcas_descend_now = 'Descend! Descend now!'; tcas_level = 'Level off.'; tcas_clear = 'Clear of conflict.'
}
$hours = 'one', 'two', 'three', 'four', 'five', 'six', 'seven', 'eight', 'nine', 'ten', 'eleven', 'twelve'
for ($i = 1; $i -le 12; $i++) { $at = "Traffic, $($hours[$i - 1]) o'clock"; $say["tfc_$i"] = "$at."; $say["tfc_${i}_high"] = "$at, high."; $say["tfc_${i}_low"] = "$at, low." }
foreach ($k in $say.Keys) {
    if (-not $All -and (Test-Path "$out\$k.wav")) { continue }
    $s.Rate = if ($k -match '^(h\d|tfc_|tcas_)') { 2 } else { 1 }
    $s.SetOutputToWaveFile("$raw\$k.wav", $f); $s.Speak($say[$k])
}
$s.Dispose()
python "$PSScriptRoot\make_sounds.py" $raw $out
if ($LASTEXITCODE) { throw 'the sounds could not be processed' }

param([string]$voice, [string]$text, [int]$vol=100)
Add-Type -AssemblyName System.Speech
$s = New-Object System.Speech.Synthesis.SpeechSynthesizer
$s.SelectVoice($voice); $s.Volume = $vol; $s.Rate = -1
$s.Speak($text)

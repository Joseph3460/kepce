# Paketi, MSYS2 yolda yokken gerçek Windows penceresiyle dener ve görüntü alır.
param([string]$Paket, [string]$Shots)
$ErrorActionPreference = "Stop"
$env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
$env:KEPCE_TEST = "1"
New-Item -ItemType Directory -Force goruntuler | Out-Null
$bin = (Resolve-Path "$Paket/bin").Path
$hata = 0

foreach ($arac in "yt-dlp.exe --version", "ffmpeg.exe -version", "kepce-cli.exe --version") {
  $ad, $secenek = $arac -split " "
  $cikti = @(& "$bin/$ad" $secenek 2>&1)[0]
  Write-Output "$ad -> $cikti (çıkış $LASTEXITCODE)"
  if ($LASTEXITCODE -ne 0) { $hata++ }
}

# Kapalı Kepçe'yi köprü açabilmeli (tarayıcının yaptığı gibi)
$psi = New-Object System.Diagnostics.ProcessStartInfo "$bin/kepce-host.exe"
$psi.UseShellExecute = $false; $psi.RedirectStandardInput = $true; $psi.RedirectStandardOutput = $true
$kopru = [System.Diagnostics.Process]::Start($psi)
$ileti = [Text.Encoding]::UTF8.GetBytes('{"type":"discard","id":0}')
$akis = $kopru.StandardInput.BaseStream
$akis.Write([BitConverter]::GetBytes([uint32]$ileti.Length), 0, 4); $akis.Write($ileti, 0, $ileti.Length); $akis.Flush()
$bas = New-Object byte[] 4
$oku = $kopru.StandardOutput.BaseStream.ReadAsync($bas, 0, 4)
if ($oku.Wait(20000) -and $oku.Result -eq 4) {
  $govde = New-Object byte[] ([BitConverter]::ToUInt32($bas, 0)); [void]$kopru.StandardOutput.BaseStream.Read($govde, 0, $govde.Length)
  $yanit = [Text.Encoding]::UTF8.GetString($govde)
} else { $yanit = "yanıt yok" }
Write-Output "köprü -> $yanit"
if ($yanit -notmatch '"ok":true') { $hata++ }
$kopru.StandardInput.Close(); Start-Sleep 2
$acik = @(Get-Process kepce -ErrorAction SilentlyContinue).Count
Write-Output "köprü kapanınca Kepçe açık mı: $acik"
if ($acik -ne 1) { $hata++ }

# İkinci kez açınca pencere görünmeli
Start-Process "$bin/kepce.exe"; Start-Sleep 6
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
$ekran = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
$resim = New-Object System.Drawing.Bitmap $ekran.Width, $ekran.Height
[System.Drawing.Graphics]::FromImage($resim).CopyFromScreen($ekran.Location, [System.Drawing.Point]::Empty, $ekran.Size)
$resim.Save("$PWD/goruntuler/windows-ekrani.png")
$pencere = (Get-Process kepce -ErrorAction SilentlyContinue).MainWindowTitle
Write-Output "pencere başlığı: $pencere"
if (-not $pencere) { $hata++ }
Get-Process kepce -ErrorAction SilentlyContinue | Stop-Process

# Bütün pencerelerin görüntüsü ve gerçek tıklamalar
Copy-Item $Shots $bin
$env:QT_QUICK_BACKEND = "software"
$env:PATH += ";$env:RUNNER_TEMP\msys64\ucrt64\bin"  # deneme sunucusu Python ister
$p = Start-Process "$bin/ui_shots.exe" "$PWD/goruntuler" -PassThru -NoNewWindow -RedirectStandardOutput o.txt -RedirectStandardError e.txt
if (-not $p.WaitForExit(120000)) { $p.Kill(); Write-Output "ui_shots zaman aşımı" }
Get-Content o.txt, e.txt | Select-Object -First 60
Write-Output "ui_shots çıkış $($p.ExitCode)"
Remove-Item "$bin/ui_shots.exe" -ErrorAction SilentlyContinue
if ($p.ExitCode -ne 0) { $hata++ }
Write-Output "PAKET HATASI: $hata"
exit $hata

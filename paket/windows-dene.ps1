# Paketi, MSYS2 yolda yokken gerçek Windows penceresiyle dener ve görüntü alır.
param([string]$Kurulum, [string]$Shots)
$ErrorActionPreference = "Stop"
$env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
$env:KEPCE_TEST = "1"
New-Item -ItemType Directory -Force goruntuler | Out-Null
$hata = 0
Start-Process (Resolve-Path $Kurulum).Path "/S" -Wait
$bin = "$env:LOCALAPPDATA\Programs\Kepce\bin"
Write-Output "kuruldu: $(Test-Path "$bin/kepce.exe"), menü: $(Test-Path "$env:APPDATA\Microsoft\Windows\Start Menu\Programs\Kepçe.lnk")"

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
# Açıkken üstüne kurulum dosyalara dokunmamalı
$p = Start-Process (Resolve-Path $Kurulum).Path "/S" -PassThru -Wait
Write-Output "açıkken kurulum çıkış $($p.ExitCode) (beklenen 2)"
if ($p.ExitCode -ne 2) { $hata++ }
Get-Process kepce -ErrorAction SilentlyContinue | Stop-Process; Start-Sleep 1

# Gerçek Firefox: eklenti -> köprü -> Kepçe -> yt-dlp
$python = "$env:RUNNER_TEMP\msys64\ucrt64\bin"
$eski = $env:PATH; $env:PATH += ";$python"; $env:PYTHONUTF8 = "1"
$p = Start-Process "$python/python3.exe" "-u tests/e2e_windows.py `"$bin`"" -PassThru -NoNewWindow -RedirectStandardOutput e2e-o.log -RedirectStandardError e2e-e.log
[void]$p.Handle
if (-not $p.WaitForExit(200000)) { $p.Kill(); Write-Output "Firefox denemesi zaman aşımı" }
Get-Content e2e-o.log, e2e-e.log | Select-Object -Last 40
if ($p.ExitCode -ne 0) { $hata++ }
Get-Process firefox -ErrorAction SilentlyContinue | Stop-Process -Force

# Bütün pencerelerin görüntüsü ve gerçek tıklamalar
Copy-Item $Shots $bin
$env:QT_QUICK_BACKEND = "software"
$isler = foreach ($gorunum in "acik", "koyu") {
  Start-Process "$bin/ui_shots.exe" "$PWD/goruntuler/$gorunum", $gorunum -PassThru -NoNewWindow -RedirectStandardOutput "$gorunum-o.txt" -RedirectStandardError "$gorunum-e.txt"
}
foreach ($p in $isler) {
  [void]$p.Handle
  if (-not $p.WaitForExit(120000)) { $p.Kill(); Write-Output "ui_shots zaman aşımı" }
  Write-Output "ui_shots çıkış $($p.ExitCode)"
  if ($p.ExitCode -ne 0) { $hata++ }
}
Get-Content *-o.txt, *-e.txt | Where-Object { $_ -notmatch "^TAMAM" } | Select-Object -First 40
Remove-Item "$bin/ui_shots.exe" -ErrorAction SilentlyContinue
$env:PATH = $eski
Get-Process kepce -ErrorAction SilentlyContinue | Stop-Process; Start-Sleep 1

# Eski yt-dlp'yi Kepçe kendisi güncelliyor mu? (açılıştan 60 sn sonra bakar)
$surumler = (Invoke-RestMethod "https://api.github.com/repos/yt-dlp/yt-dlp/releases?per_page=2" -Headers @{ Authorization = "Bearer $env:GH_TOKEN" }).tag_name
Invoke-WebRequest "https://github.com/yt-dlp/yt-dlp/releases/download/$($surumler[1])/yt-dlp.exe" -OutFile "$bin\yt-dlp.exe"
$once = & "$bin\yt-dlp.exe" --version
Set-Content "$env:LOCALAPPDATA\kepce\kepce.conf" "[videoIndirici]`nkendiliginden=true"
Start-Process "$bin\kepce.exe" "--background"
foreach ($i in 1..50) { Start-Sleep 3; if ((Get-Item "$bin\yt-dlp.exe").Length -gt 0 -and $i -gt 20 -and -not (Test-Path "$bin\yt-dlp.exe.eski")) { if ((& "$bin\yt-dlp.exe" --version 2>$null) -eq $surumler[0]) { break } } }
$sonra = & "$bin\yt-dlp.exe" --version
Write-Output "yt-dlp güncelleme: $once -> $sonra (beklenen $($surumler[0])), artık dosya: $(Test-Path "$bin\yt-dlp.exe.eski")"
if ($sonra -ne $surumler[0]) { $hata++ }
Get-Process kepce -ErrorAction SilentlyContinue | Stop-Process; Start-Sleep 1

# Kaldırma
Start-Process "$bin\..\kaldir.exe" "/S" -Wait; Start-Sleep 5
$kalan = (Test-Path $bin) -or (Test-Path "HKCU:\Software\Mozilla\NativeMessagingHosts\io.github.joseph3460.kepce")
Write-Output "kaldırınca geriye kalan var mı: $kalan"
if ($kalan) { $hata++ }
Write-Output "PAKET HATASI: $hata"
exit $hata

@echo off
rem ===========================================================================
rem  Claude AI fuer VCMI 1.7.5 - Installation und Update (Windows x64)
rem
rem  Doppelklick genuegt. Die Datei nimmt die neueste Fassung aus dem Ordner
rem  "Claude AI - Paket" und
rem    1. prueft sie (SHA-256),
rem    2. legt eine Kopie deines VCMI-FairAI im Ordner "VCMI-ClaudeAI" an und
rem       setzt Claude AI hinein (KI, Launcher, Spielprofil),
rem    3. legt beim ersten Mal den Ordner "Einstellungen-ClaudeAI" an, eine
rem       Kopie deiner Einstellungen, in der Claude AI als KI eingetragen ist,
rem    4. legt die Startdatei "VCMI mit Claude AI starten.bat" an.
rem
rem  Im Launcher stehen unter "Einstellungen", Abschnitt "Kuenstliche Intelligenz",
rem  dann Claude AI, FairAI, Nullkiller2, BattleAI und MMAI nebeneinander (und
rem  GPTAI, wenn es den Ordner VCMI-GPT gibt).
rem
rem  Deine anderen VCMI-Ordner und deren Einstellungen werden nur gelesen.
rem  Spieldaten, Karten, Mods und Spielstaende werden gemeinsam genutzt
rem  (Dokumente\My Games\vcmi).
rem ===========================================================================
setlocal
title Claude AI fuer VCMI - Installation und Update
set "CLAUDEAI_SELF=%~f0"
set "CLAUDEAI_BASE=%~dp0"
powershell.exe -NoProfile -ExecutionPolicy Bypass -Command "$t=[IO.File]::ReadAllText($env:CLAUDEAI_SELF,[Text.Encoding]::UTF8); $m='#:CLAUDEAI-'+'POWERSHELL:'; Invoke-Expression $t.Substring($t.IndexOf($m))"
set "CLAUDEAI_RC=%ERRORLEVEL%"
echo.
if not "%CLAUDEAI_RC%"=="0" goto ende
choice /c JN /n /m "VCMI mit Claude AI jetzt starten? [J/N] "
if errorlevel 2 exit /b 0
call "%~dp0VCMI mit Claude AI starten.bat"
exit /b 0
:ende
pause
exit /b %CLAUDEAI_RC%

#:CLAUDEAI-POWERSHELL:
# Ab hier PowerShell (Windows PowerShell 5.1 genügt). Der Teil oben startet diesen Teil.

$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
try { [Net.ServicePointManager]::SecurityProtocol = [Net.ServicePointManager]::SecurityProtocol -bor [Net.SecurityProtocolType]::Tls12 } catch { }

$base       = $env:CLAUDEAI_BASE.TrimEnd('\', '/')
$pack       = Join-Path $base 'Claude AI - Paket'
$packZip    = Join-Path $pack 'ClaudeAI-Paket.zip'
$packInfo   = Join-Path $pack 'Version.txt'
$install    = Join-Path $base 'VCMI-ClaudeAI'
$oldInstall = Join-Path $base 'VCMI-ClaudeAI.alt'
$config     = Join-Path $base 'Einstellungen-ClaudeAI'
$work       = Join-Path $base '_temp-ClaudeAI'
$utf8       = New-Object System.Text.UTF8Encoding($false)

# Nur falls kein passendes VCMI im Ordner liegt: das öffentliche FairAI-Paket aus deinem Fork dient als Grundlage.
$source     = 'https://github.com/MassGnolllls/vcmi/releases/download/fairai-latest'
$zipName    = 'VCMI-FairAI-windows-x64.zip'
$hashName   = 'VCMI-FairAI-windows-x64.sha256'

function Say([string]$text, [string]$color = 'Gray')
{
	Write-Host $text -ForegroundColor $color
}

function Stop-Setup([string]$text)
{
	Write-Host ''
	Write-Host ('FEHLER: ' + $text) -ForegroundColor Red
	Write-Host 'Deine anderen VCMI-Ordner wurden nicht verändert.' -ForegroundColor Yellow
	Write-Host 'Du kannst diese Datei jederzeit noch einmal starten.' -ForegroundColor Yellow
	exit 1
}

function Remove-Tree([string]$path)
{
	for($round = 0; ($round -lt 5) -and (Test-Path -LiteralPath $path); $round++)
	{
		try { [IO.Directory]::Delete($path, $true) }
		catch { Start-Sleep -Milliseconds 700 }
	}
	if(Test-Path -LiteralPath $path)
	{
		throw ('Der Ordner ' + $path + ' lässt sich nicht löschen. Ist darin noch etwas geöffnet?')
	}
}

function Get-Hash([string]$path)
{
	return (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLower()
}

function Get-File([string]$name, [string]$target, [bool]$showProgress)
{
	$url = $source + '/' + $name
	if(Test-Path -LiteralPath $target) { Remove-Item -LiteralPath $target -Force }
	$curl = Join-Path $env:SystemRoot 'System32\curl.exe'
	if(Test-Path -LiteralPath $curl)
	{
		if($showProgress) { & $curl -L --fail --retry 3 --progress-bar -o $target $url }
		else { & $curl -L --fail --retry 3 --silent --show-error -o $target $url }
		if($LASTEXITCODE -ne 0) { throw ('Download von ' + $name + ' fehlgeschlagen (curl meldet ' + $LASTEXITCODE + ').') }
	}
	else
	{
		Invoke-WebRequest -Uri $url -OutFile $target -UseBasicParsing
	}
	if(-not (Test-Path -LiteralPath $target)) { throw ('Download von ' + $name + ' fehlgeschlagen.') }
}

function Expand-Zip([string]$zip, [string]$target)
{
	Remove-Tree $target
	New-Item -ItemType Directory -Force -Path $target | Out-Null
	$tar = Join-Path $env:SystemRoot 'System32\tar.exe'
	if(Test-Path -LiteralPath $tar)
	{
		& $tar -xf $zip -C $target
		if($LASTEXITCODE -ne 0) { throw ('Entpacken fehlgeschlagen (tar meldet ' + $LASTEXITCODE + ').') }
	}
	else
	{
		Expand-Archive -LiteralPath $zip -DestinationPath $target -Force
	}
}

# Setzt einen Eintrag im Abschnitt "ai" einer settings.json.
# (Kein ConvertTo-Json: VCMI liest keine \u-Schreibweise, die PowerShell dabei erzeugt.)
function Set-AI([string]$text, [string]$key, [string]$value)
{
	$entry = '"' + $key + '" : "' + $value + '"'
	$pattern = '"' + $key + '"\s*:\s*"[^"]*"'
	if([regex]::IsMatch($text, $pattern))
	{
		return [regex]::Replace($text, $pattern, $entry)
	}
	$m = [regex]::Match($text, '"ai"\s*:\s*\{')
	if($m.Success)
	{
		$cut = $m.Index + $m.Length
		$rest = $text.Substring($cut)
		$sep = ','
		if($rest.TrimStart().StartsWith('}')) { $sep = '' }
		return $text.Substring(0, $cut) + "`r`n`t`t" + $entry + $sep + $rest
	}
	$i = $text.IndexOf('{')
	if($i -lt 0)
	{
		return "{`r`n`t`"ai`" : {`r`n`t`t" + $entry + "`r`n`t}`r`n}`r`n"
	}
	$rest = $text.Substring($i + 1)
	$sep = ','
	if($rest.TrimStart().StartsWith('}')) { $sep = '' }
	return $text.Substring(0, $i + 1) + "`r`n`t`"ai`" : {`r`n`t`t" + $entry + "`r`n`t}" + $sep + $rest
}

try
{
	Say ''
	Say 'Claude AI für VCMI 1.7.5 - Installation und Update' 'White'
	Say '==================================================' 'White'
	Say ('Ordner: ' + $base)
	Say ''

	# ---- läuft dieses VCMI gerade?
	foreach($p in @(Get-Process -Name @('VCMI_launcher', 'VCMI_client', 'VCMI_server', 'VCMI_mapeditor') -ErrorAction SilentlyContinue))
	{
		$exe = $null
		try { $exe = $p.Path } catch { }
		if($exe -and $exe.StartsWith($install, [System.StringComparison]::OrdinalIgnoreCase))
		{
			Stop-Setup 'VCMI mit Claude AI läuft noch. Bitte schließen und diese Datei noch einmal starten.'
		}
	}

	# ---- welche Fassung liegt bereit, welche ist installiert?
	Say '1/4  Prüfe die neueste Fassung ...' 'Cyan'
	if((-not (Test-Path -LiteralPath $packZip)) -or (-not (Test-Path -LiteralPath $packInfo)))
	{
		throw 'Im Ordner "Claude AI - Paket" fehlen ClaudeAI-Paket.zip oder Version.txt. Bitte Claude Bescheid geben.'
	}
	$info = [IO.File]::ReadAllText($packInfo, $utf8)
	$mv = [regex]::Match($info, '(?m)^Version:\s*(.+?)\s*$')
	$mp = [regex]::Match($info, '(?m)^Paket:\s*([0-9a-fA-F]{64})\s*$')
	$mb = [regex]::Match($info, '(?m)^Basis:\s*([0-9a-fA-F]{64})\s*$')
	if((-not $mv.Success) -or (-not $mp.Success) -or (-not $mb.Success)) { throw 'Version.txt im Ordner "Claude AI - Paket" ist unvollständig. Bitte Claude Bescheid geben.' }
	$newVersion = $mv.Groups[1].Value
	$wantHash = $mp.Groups[1].Value.ToLower()
	$wantLib = $mb.Groups[1].Value.ToLower()
	if((Get-Hash $packZip) -ne $wantHash)
	{
		throw 'Die Prüfsumme des Pakets stimmt nicht. Vielleicht wird es gerade kopiert: bitte in einer Minute noch einmal starten.'
	}

	$haveVersion = ''
	$haveFile = Join-Path $install 'ClaudeAI-version.txt'
	if(Test-Path -LiteralPath $haveFile) { $haveVersion = ([IO.File]::ReadAllText($haveFile)).Trim() }
	$current = ($haveVersion -eq $newVersion) -and (Test-Path -LiteralPath (Join-Path $install 'VCMI_launcher.exe')) -and (Test-Path -LiteralPath (Join-Path (Join-Path $install 'AI') 'ClaudeAI.dll'))

	if($current)
	{
		Say ('     Fassung ' + $newVersion + ' ist bereits installiert.') 'Green'
	}
	else
	{
		if($haveVersion) { Say ('     Installiert: ' + $haveVersion) }
		Say ('     Neu:         ' + $newVersion) 'Green'
		Remove-Tree $work
		New-Item -ItemType Directory -Force -Path $work | Out-Null

		# ---- Grundlage: ein VCMI, für dessen VCMI_lib.dll Claude AI gebaut ist
		Say '2/4  Lege die Kopie von VCMI an ...' 'Cyan'
		$from = $null
		foreach($name in @('VCMI-FairAI', 'VCMI-GPT', 'VCMI-FairAI-Test'))
		{
			$lib = Join-Path (Join-Path $base $name) 'VCMI_lib.dll'
			if((-not $from) -and (Test-Path -LiteralPath $lib) -and ((Get-Hash $lib) -eq $wantLib)) { $from = Join-Path $base $name }
		}
		if(-not $from)
		{
			Say '     Kein passendes VCMI im Ordner - lade das FairAI-Paket aus deinem Fork (90 MB, bitte warten) ...'
			$zip = Join-Path $work $zipName
			$hashFile = Join-Path $work $hashName
			Get-File $hashName $hashFile $false
			Get-File $zipName $zip $true
			if((Get-Hash $zip) -ne ([IO.File]::ReadAllText($hashFile)).Trim().ToLower()) { throw 'Die Prüfsumme des geladenen VCMI stimmt nicht. Bitte noch einmal starten.' }
			$unpack = Join-Path $work 'vcmi'
			Expand-Zip $zip $unpack
			$launcher = Get-ChildItem -LiteralPath $unpack -Recurse -Filter 'VCMI_launcher.exe' | Select-Object -First 1
			if(-not $launcher) { throw 'Im geladenen Paket fehlt VCMI_launcher.exe.' }
			$from = $launcher.Directory.FullName
			if((Get-Hash (Join-Path $from 'VCMI_lib.dll')) -ne $wantLib) { throw 'Das VCMI aus dem Fork passt nicht zu dieser Fassung von Claude AI. Bitte Claude Bescheid geben.' }
		}
		$new = Join-Path $work 'neu'
		New-Item -ItemType Directory -Force -Path $new | Out-Null
		Copy-Item -Path (Join-Path $from '*') -Destination $new -Recurse -Force
		Say ('     Grundlage: ' + (Split-Path $from -Leaf))

		# ---- Claude AI hinein
		Say '3/4  Setze Claude AI ein ...' 'Cyan'
		$files = Join-Path $work 'paket'
		Expand-Zip $packZip $files
		foreach($need in @('VCMI_launcher.exe', 'AI/ClaudeAI.dll', 'config/ai/claudeai/profile.json', 'config/schemas/settings.json'))
		{
			if(-not (Test-Path -LiteralPath (Join-Path $files $need))) { throw ('Im Paket fehlt ' + $need + '. Bitte Claude Bescheid geben.') }
		}
		Copy-Item -Path (Join-Path $files '*') -Destination $new -Recurse -Force

		# GPT AI kommt mit in die Auswahl, wenn sie im Ordner VCMI-GPT liegt (sie wird nur kopiert)
		$gpt = Join-Path (Join-Path (Join-Path $base 'VCMI-GPT') 'AI') 'GPTAI.dll'
		if(Test-Path -LiteralPath $gpt)
		{
			Copy-Item -LiteralPath $gpt -Destination (Join-Path $new 'AI') -Force
			$schema = Join-Path (Join-Path (Join-Path $new 'config') 'schemas') 'settings.json'
			$text = [IO.File]::ReadAllText($schema)
			if(-not $text.Contains('"GPTAI"')) { [IO.File]::WriteAllText($schema, $text.Replace('"ClaudeAI" ]', '"ClaudeAI", "GPTAI" ]'), $utf8) }
			Say '     GPT AI aus VCMI-GPT übernommen.'
		}

		# ---- eigene Einstellungen: Pfad eintragen
		$dirs = "{`r`n`t`"userConfigPath`" : `"" + $config.Replace('\', '/') + "`"`r`n}`r`n"
		[IO.File]::WriteAllText((Join-Path (Join-Path $new 'config') 'dirs.json'), $dirs, $utf8)
		[IO.File]::WriteAllText((Join-Path $new 'ClaudeAI-version.txt'), $newVersion + "`r`n", $utf8)

		# ---- alten Stand beiseite, neuen an seinen Platz
		Remove-Tree $oldInstall
		if(Test-Path -LiteralPath $install) { Rename-Item -LiteralPath $install -NewName (Split-Path $oldInstall -Leaf) }
		try
		{
			Move-Item -LiteralPath $new -Destination $install
		}
		catch
		{
			if((-not (Test-Path -LiteralPath $install)) -and (Test-Path -LiteralPath $oldInstall))
			{
				Rename-Item -LiteralPath $oldInstall -NewName (Split-Path $install -Leaf)
			}
			throw
		}
		try { Remove-Tree $oldInstall } catch { Say ('     Hinweis: ' + $_.Exception.Message) 'Yellow' }
	}
	try { Remove-Tree $work } catch { }

	# ---- Einstellungen dieses VCMI: beim ersten Mal eine Kopie deiner bisherigen, danach bleiben sie, wie sie sind
	Say '4/4  Einstellungen und Startdatei ...' 'Cyan'
	$settings = Join-Path $config 'settings.json'
	if(-not (Test-Path -LiteralPath $settings))
	{
		New-Item -ItemType Directory -Force -Path $config | Out-Null
		$oldConfig = Join-Path $base 'Einstellungen'
		if(-not (Test-Path -LiteralPath (Join-Path $oldConfig 'settings.json')))
		{
			$oldConfig = ''
			$documents = [Environment]::GetFolderPath('MyDocuments')
			if($documents) { $oldConfig = Join-Path (Join-Path (Join-Path $documents 'My Games') 'vcmi') 'config' }
		}
		if($oldConfig -and (Test-Path -LiteralPath $oldConfig))
		{
			Copy-Item -Path (Join-Path $oldConfig '*') -Destination $config -Recurse -Force
			Say '     Deine VCMI-Einstellungen (Mods, Tasten, Auflösung) wurden übernommen.'
		}
		$text = ''
		if(Test-Path -LiteralPath $settings) { $text = [IO.File]::ReadAllText($settings) }
		foreach($key in @('adventureEnemyAI', 'adventureAlliedAI', 'combatEnemyAI', 'combatAlliedAI')) { $text = Set-AI $text $key 'ClaudeAI' }
		[IO.File]::WriteAllText($settings, $text, $utf8)
		Say '     Claude AI ist für Gegner, Verbündete und Autokampf eingetragen (neutrale Truppen: wie bisher).' 'Green'
	}
	else
	{
		Say '     Deine Claude-AI-Einstellungen bleiben, wie sie sind.'
	}

	$start = Join-Path $base 'VCMI mit Claude AI starten.bat'
	if(-not (Test-Path -LiteralPath $start))
	{
		$lines = @(
			'@echo off',
			'rem Startet das VCMI mit Claude AI (Ordner VCMI-ClaudeAI). Andere VCMI-Fenster vorher schliessen.',
			'rem Claude AI bringt ihr Spielprofil selbst mit (VCMI-ClaudeAI\config\ai\claudeai\profile.json).',
			'rem FairAI bekommt dieselben Schalter wie in "VCMI mit FairAI (spall) starten.bat".',
			'setlocal EnableExtensions DisableDelayedExpansion',
			'set "ROOT=%~dp0VCMI-ClaudeAI"',
			'if not exist "%ROOT%\VCMI_launcher.exe" goto fehlt',
			'set "CAI_PARAMS="',
			'set "FAI_PARAMS="',
			'set "FAI_SEATS="',
			'set "ARENA_NEUTRAL_AI="',
			'set "FAIRAI=%~dp0VCMI mit FairAI (spall) starten.bat"',
			'if exist "%FAIRAI%" for /f "usebackq tokens=1* delims==" %%A in (`findstr /b /c:"set FAI_PARAMS=" "%FAIRAI%"`) do set "FAI_PARAMS=%%B"',
			'start "" /D "%ROOT%" "%ROOT%\VCMI_launcher.exe"',
			'exit /b 0',
			':fehlt',
			'echo Bitte zuerst "Claude AI installieren oder aktualisieren.bat" starten.',
			'pause',
			'exit /b 1'
		)
		[IO.File]::WriteAllText($start, ($lines -join "`r`n") + "`r`n", [Text.Encoding]::ASCII)
	}

	Say ''
	Say 'Fertig.' 'Green'
	Say ('Installiert ist Claude AI, Fassung ' + $newVersion + '.')
	Say 'Starten: "VCMI mit Claude AI starten.bat" in diesem Ordner.'
	Say 'KI wählen: im Launcher unter "Einstellungen", Abschnitt "Künstliche Intelligenz".'
	exit 0
}
catch
{
	Stop-Setup $_.Exception.Message
}

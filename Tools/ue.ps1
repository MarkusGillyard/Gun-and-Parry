# Engine commands for Gun & Parry on a Windows 11 PC. The Windows twin of Tools/ue.sh.
# Copyright 2026-2027 Cinqic. All rights reserved.
#
#   powershell -ExecutionPolicy Bypass -File Tools\ue.ps1 <command> [args]
#
#   make_windows                    everything for a Windows build: check, test, package, zip (Tools\make_windows.cmd)
#   check_setup                     are the engine, Visual Studio, Git LFS files and disk space there?
#   build_editor                    build the editor module (Visual Studio 2022 C++ toolchain)
#   run_tests [filter]              Unreal automation tests, headless (core tests: Tests\Core\run.sh on Linux)
#   run_game [game args...]         the game from the editor build, in a window
#   editor                          open the editor
#   package_win64 [Shipping|Development]
#                                   build, cook, stage and package Win64 into $GP_STORAGE\builds\
#   release_win64 [Shipping|Development]
#                                   wrap the newest package with VERSION.txt and SHA256SUMS, and zip it
#
# Environment:
#   GP_ENGINE   UE 5.8.4 root (default C:\Program Files\Epic Games\UE_5.8)
#   GP_STORAGE  where the DDC, staging, packages and releases go (default <repo>\..\GunParry-Storage)
#
# Like ue.sh, packaging refuses a dirty tree (GP_ALLOW_DIRTY=1 overrides) so every package names
# its commit, and nothing is ever deleted: each package and release goes to a new folder.
[CmdletBinding()]
param(
	[Parameter(Position = 0)][string]$Command = "",
	[Parameter(Position = 1, ValueFromRemainingArguments = $true)][string[]]$Rest = @()
)
$ErrorActionPreference = "Stop"

$Repo = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$Project = Join-Path $Repo "GunParry.uproject"
$Engine = if ($env:GP_ENGINE) { $env:GP_ENGINE } else { "C:\Program Files\Epic Games\UE_5.8" }
$Storage = if ($env:GP_STORAGE) { $env:GP_STORAGE } else { Join-Path (Split-Path $Repo -Parent) "GunParry-Storage" }
$DdcArgs = @("-ddc=InstalledNoZenLocalFallback", "-LocalDataCachePath=$Storage\ddc")

function Fail([string]$Message) { Write-Host "STOPPED: $Message" -ForegroundColor Red; exit 1 }

function Check-Engine {
	$versionFile = Join-Path $Engine "Engine\Build\Build.version"
	if (-not (Test-Path $versionFile)) { Fail "no engine at $Engine (set GP_ENGINE)" }
	$v = Get-Content $versionFile -Raw | ConvertFrom-Json
	$version = "$($v.MajorVersion).$($v.MinorVersion).$($v.PatchVersion)"
	# The project was made in 5.8.4; the launcher may only offer a later 5.8 fix.
	if ($v.MajorVersion -ne 5 -or $v.MinorVersion -ne 8 -or $v.PatchVersion -lt 4) { Fail "expected Unreal Engine 5.8.4 or a later 5.8, found $version" }
	$script:EngineVersion = $version
	foreach ($d in "ddc", "builds", "staging", "release", "logs") { New-Item -ItemType Directory -Force -Path (Join-Path $Storage $d) | Out-Null }
}

# Windows PowerShell 5.1 turns a program's first line of stderr into a fatal error when its output is
# redirected under "Stop", so programs run under "Continue" and only their exit code counts.
function Invoke-Logged([string]$Exe, [string[]]$Arguments, [string]$Log, [switch]$Quiet) {
	$ErrorActionPreference = "Continue"
	if ($Quiet) { & $Exe @Arguments *> $Log } else { & $Exe @Arguments 2>&1 | ForEach-Object { "$_" } | Tee-Object -FilePath $Log | Out-Host }
	$script:ExitCode = $LASTEXITCODE
}

function Check-Setup {
	Check-Engine
	if (-not (Get-Command git -ErrorAction SilentlyContinue)) { Fail "Git is not installed (guide, step 3)" }
	# Without Git LFS the models, sounds and maps are little text files.
	$map = Join-Path $Repo "Content\GunParry\Maps\L_Undercroft.umap"
	if (-not (Test-Path $map) -or (Get-Item $map).Length -lt 2000) { Fail "the game's files are missing: run 'git lfs install' and 'git lfs pull'" }
	if (-not $env:GP_SKIP_VS_CHECK) {
		$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
		if (-not (Test-Path $vswhere)) { Fail "Visual Studio is not installed (guide, step 2)" }
		$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationVersion
		if (-not $vs) { Fail "Visual Studio has no C++ tools: add 'Game development with C++' in its installer (guide, step 2)" }
		Write-Output "Visual Studio $vs"
	}
	$free = [math]::Round((Get-Item $Storage).PSDrive.Free / 1GB)
	$need = if ($env:GP_MIN_FREE_GB) { [int]$env:GP_MIN_FREE_GB } else { 25 }
	if ($free -lt $need) { Fail "needs about $need GB free for the build, found $free GB" }
	Write-Output "setup looks right: Unreal Engine $EngineVersion, $free GB free"
}

function Invoke-Checked([string]$Exe, [string[]]$Arguments) {
	& $Exe @Arguments
	if ($LASTEXITCODE -ne 0) { Fail "$Exe exited with $LASTEXITCODE" }
}

function Build-Editor {
	Check-Engine
	Invoke-Checked (Join-Path $Engine "Engine\Build\BatchFiles\Build.bat") @("GunParryEditor", "Win64", "Development", "-Project=$Project", "-WaitMutex")
}

function Run-Tests([string]$Filter = "GunParry") {
	Check-Engine
	$log = Join-Path $Storage ("logs\tests-" + (Get-Date -Format "yyyyMMdd-HHmmss") + ".log")
	$exe = Join-Path $Engine "Engine\Binaries\Win64\UnrealEditor-Cmd.exe"
	$testArgs = @($Project) + $DdcArgs + @("-nullrhi", "-unattended", "-nopause", "-nosplash", "-NoSound",
		"-ExecCmds=Automation RunTests $Filter; Quit", "-TestExit=Automation Test Queue Empty", "-log", "-stdout")
	Invoke-Logged $exe $testArgs $log -Quiet
	$text = Get-Content $log
	$passed = @($text | Select-String -SimpleMatch "Result={Success}").Count
	$failed = @($text | Select-String -SimpleMatch "Result={Fail}").Count
	Write-Output "automation tests: passed $passed, failed $failed  (log: $log)"
	$text | Select-String -SimpleMatch "Result={Fail}" | ForEach-Object { Write-Output $_.Line }
	if ($failed -ne 0 -or $passed -eq 0) { exit 1 }
}

function Run-Game([string[]]$GameArgs) {
	Check-Engine
	& (Join-Path $Engine "Engine\Binaries\Win64\UnrealEditor.exe") $Project @DdcArgs -game -windowed -ResX=1920 -ResY=1080 -log -NoSplash @GameArgs
}

function Open-Editor {
	Check-Engine
	& (Join-Path $Engine "Engine\Binaries\Win64\UnrealEditor.exe") $Project @DdcArgs
}

function Package-Win64([string]$Cfg = "Shipping") {
	if ($Cfg -ne "Shipping" -and $Cfg -ne "Development") { Fail "configuration must be Shipping or Development" }
	Check-Engine
	$dirty = git -C $Repo status --porcelain
	if ($dirty -and -not $env:GP_ALLOW_DIRTY) { Fail "commit first: the package must name its commit (GP_ALLOW_DIRTY=1 overrides)" }
	$drive = (Get-Item $Storage).PSDrive
	if ($drive.Free -lt 8GB) { Fail "packaging needs 8 GB free on $($drive.Name):" }
	$rev = (git -C $Repo rev-parse --short=10 HEAD).Trim()
	$stamp = Get-Date -Format "yyyyMMdd-HHmmss"
	$out = Join-Path $Storage "builds\$rev-$Cfg-$stamp"
	$staging = Join-Path $Storage "staging\$rev-$Cfg-$stamp"
	New-Item -ItemType Directory -Force -Path $out | Out-Null
	Build-Editor
	$uat = @("BuildCookRun", "-project=$Project", "-platform=Win64", "-clientconfig=$Cfg", "-target=GunParry", "-installed",
		"-nop4", "-utf8output", "-nocompileeditor", "-skipbuildeditor", "-unrealexe=UnrealEditor-Cmd.exe", "-build", "-cook",
		"-stage", "-pak", "-iostore", "-compressed", "-package", "-archive", "-unattended", "-stagingdirectory=$staging",
		"-archivedirectory=$out") + $DdcArgs
	if ($Cfg -eq "Shipping") { $uat += "-nodebuginfo" }
	Invoke-Logged (Join-Path $Engine "Engine\Build\BatchFiles\RunUAT.bat") $uat (Join-Path $out "package.log")
	if ($ExitCode -ne 0) { Fail "packaging failed ($ExitCode); see $out\package.log" }
	$game = Join-Path $out "Windows"
	if (-not (Test-Path (Join-Path $game "GunParry.exe"))) { Fail "no GunParry.exe in $game" }
	"$((git -C $Repo rev-parse HEAD).Trim()) $Cfg" | Set-Content -Encoding ascii (Join-Path $game "REVISION.txt")
	$game | Set-Content -Encoding utf8 (Join-Path $Storage "builds\latest-win64-$Cfg.txt")
	Write-Output "package: $game"
}

function Release-Win64([string]$Cfg = "Shipping") {
	Check-Engine
	$latest = Join-Path $Storage "builds\latest-win64-$Cfg.txt"
	if (-not (Test-Path $latest)) { Fail "no $Cfg package (run package_win64 $Cfg first)" }
	$src = (Get-Content $latest -Raw).Trim()
	$rev = (git -C $Repo rev-parse HEAD).Trim()
	$short = (git -C $Repo rev-parse --short=10 HEAD).Trim()
	$pkg = (Get-Content (Join-Path $src "REVISION.txt") -Raw).Trim().Split(" ")
	if ($pkg[0] -ne $rev -or $pkg[1] -ne $Cfg) { Fail "package is $($pkg -join ' '), not $rev $Cfg" }
	$ver = ((Select-String -Path (Join-Path $Repo "Config\DefaultGame.ini") -Pattern "^ProjectVersion=(.*)$").Matches[0].Groups[1].Value).Trim()
	$ruleset = (Select-String -Path (Join-Path $Repo "Source\GunParry\GPCore\GPVersion.h") -Pattern "RulesetVersion = (\d+);").Matches[0].Groups[1].Value
	$name = "GunParry-$ver-windows-x86_64"
	if ($Cfg -ne "Shipping") { $name += "-$Cfg" }
	$dest = Join-Path $Storage ("release\$short-" + (Get-Date -Format "yyyyMMdd-HHmmss"))
	$out = Join-Path $dest $name
	New-Item -ItemType Directory -Force -Path (Join-Path $out "Licenses") | Out-Null
	Copy-Item -Recurse -Path (Join-Path $src "*") -Destination $out
	Get-ChildItem $out -Filter "Manifest_*.txt" | Remove-Item
	Copy-Item (Join-Path $Repo "LICENSE") (Join-Path $out "Licenses\LICENSE.txt")
	Copy-Item (Join-Path $Repo "Docs\LICENSES.md") (Join-Path $out "Licenses\LICENSES.md")
	Copy-Item (Join-Path $Repo "SourceArt\Fonts\LICENSE-Noto.txt") (Join-Path $out "Licenses\LICENSE-Noto-OFL.txt")
	Copy-Item (Join-Path $Repo "Docs\RELEASE_NOTES.md") (Join-Path $out "RELEASE_NOTES.md")
	$dirty = git -C $Repo status --porcelain -- Source Config Content Data GunParry.uproject
	$note = if ($dirty) { " (working tree differed from the commit when released)" } else { "" }
	@(
		"Gun & Parry $ver",
		"commit: $rev$note",
		"ruleset: $ruleset",
		"configuration: $Cfg",
		"platform: Windows x86_64",
		"engine: Unreal Engine $EngineVersion",
		"built: $((Get-Date).ToUniversalTime().ToString("yyyy-MM-ddTHH:mm:ssZ"))",
		"$([char]0x00A9) 2026$([char]0x2013)2027 Cinqic. All rights reserved."
	) | Set-Content -Encoding utf8 (Join-Path $out "VERSION.txt")
	# Same format as sha256sum on Linux: "<hash>  ./<path>", sorted by path, forward slashes.
	$sums = Get-ChildItem -Recurse -File $out | Where-Object { $_.Name -ne "SHA256SUMS" } | ForEach-Object {
		$rel = "./" + $_.FullName.Substring($out.Length + 1).Replace("\", "/")
		[pscustomobject]@{ Path = $rel; Hash = (Get-FileHash -Algorithm SHA256 $_.FullName).Hash.ToLower() }
	} | Sort-Object Path
	$sums | ForEach-Object { "$($_.Hash)  $($_.Path)" } | Set-Content -Encoding ascii (Join-Path $out "SHA256SUMS")
	$zip = "$out.zip"
	Compress-Archive -Path $out -DestinationPath $zip
	"$((Get-FileHash -Algorithm SHA256 $zip).Hash.ToLower())  $name.zip" | Set-Content -Encoding ascii "$zip.sha256"
	Write-Output "release: $out"
	Get-Content (Join-Path $out "VERSION.txt")
	Get-Content "$zip.sha256"
}

function Make-Windows {
	Check-Setup
	Write-Output "1 of 3: building and testing (the first time takes longest)"
	Build-Editor
	Run-Tests
	Write-Output "2 of 3: packaging"
	Package-Win64 "Shipping"
	Write-Output "3 of 3: making the zip"
	Release-Win64 "Shipping"
}

switch ($Command) {
	"make_windows" { Make-Windows }
	"check_setup" { Check-Setup }
	"build_editor" { Build-Editor }
	"run_tests" { if ($Rest.Count -gt 0) { Run-Tests $Rest[0] } else { Run-Tests } }
	"run_game" { Run-Game $Rest }
	"editor" { Open-Editor }
	"package_win64" { if ($Rest.Count -gt 0) { Package-Win64 $Rest[0] } else { Package-Win64 } }
	"release_win64" { if ($Rest.Count -gt 0) { Release-Win64 $Rest[0] } else { Release-Win64 } }
	default { Get-Content $PSCommandPath | Select-Object -Skip 2 -First 20 | ForEach-Object { $_ -replace '^# ?', '' }; exit 2 }
}

param(
    [string]$BuildDir='out\win64',
    [string]$QtRoot='.deps\Qt',
    [string]$Redist='',
    [string]$Name='Joe-Android-Emulator-2.0.0-win-x64'
)
$ErrorActionPreference='Stop'
if($Name -notmatch '^[a-zA-Z0-9][a-zA-Z0-9._-]+$'){ throw 'Invalid output name' }
$bin=(Resolve-Path (Join-Path $BuildDir 'src\Release\JoeAndroidEmulator.exe')).Path
$qt=(Resolve-Path $QtRoot).Path
if(!$Redist){
    $vswhere=Join-Path ([Environment]::GetFolderPath('ProgramFilesX86')) 'Microsoft Visual Studio\Installer\vswhere.exe'
    $vs=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
    $Redist=Get-ChildItem -Path "$vs\VC\Redist\MSVC\*\x64\Microsoft.VC*.CRT" -Directory |
        Sort-Object FullName -Descending | Select-Object -First 1 -ExpandProperty FullName
}
if(!$Redist -or !(Test-Path "$Redist\vcruntime140.dll")){throw 'Specify an x64 VC Redistributable CRT directory'}
$root=Join-Path (Get-Location).Path 'outputs'
$stage=Join-Path $root $Name
if((Test-Path -LiteralPath $stage) -or (Test-Path -LiteralPath "$stage.zip")){throw 'Choose a new output name. Existing files are never replaced.'}
$null=New-Item -Path $stage -ItemType Directory
Copy-Item -LiteralPath $bin -Destination $stage
& "$qt\bin\windeployqt.exe" --release --no-compiler-runtime --no-opengl-sw --no-translations --no-plugins --verbose 0 "$stage\JoeAndroidEmulator.exe"
if($LASTEXITCODE){throw 'windeployqt failed'}
$platforms=New-Item -Path "$stage\platforms" -ItemType Directory
Copy-Item -LiteralPath "$qt\plugins\platforms\qwindows.dll" -Destination $platforms.FullName
Get-ChildItem -Path "$Redist\*.dll" | ForEach-Object {Copy-Item -LiteralPath $_.FullName -Destination $stage}
Copy-Item -LiteralPath "$PSScriptRoot\..\docs\Local-use.md" -Destination $stage
foreach($path in @('Qt6Core.dll','Qt6Gui.dll','Qt6Widgets.dll','Qt6Network.dll','Qt6OpenGL.dll','Qt6OpenGLWidgets.dll','platforms\qwindows.dll','msvcp140.dll')){
    if(!(Test-Path -LiteralPath (Join-Path $stage $path))){throw "Missing dependency $path"}
}
$forbidden=Get-ChildItem -LiteralPath $stage -Recurse -File | Where-Object {$_.Name -match '^(adb|emulator.*|qemu.*)\.exe$|\.(img|ini|apk|avd|key|log|p12)$'}
if($forbidden){throw 'Unexpected Android or user files found'}
Add-Type -AssemblyName System.IO.Compression.FileSystem
[IO.Compression.ZipFile]::CreateFromDirectory($stage,"$stage.zip",[IO.Compression.CompressionLevel]::Optimal,$true)
Get-FileHash -LiteralPath "$stage.zip" | Format-List Path,Hash

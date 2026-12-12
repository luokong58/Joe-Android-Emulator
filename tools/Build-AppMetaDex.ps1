param(
    [string]$Sdk = 'C:\Users\joech\Documents\ChatGPT\Joe Android Emulator\.deps\sdk',
    [string]$JavaHome = 'E:\PyCharm 2026.2.3\jbr'
)
$ErrorActionPreference = 'Stop'
$env:JAVA_HOME = $JavaHome
$env:Path = "$JavaHome\bin;$env:Path"

$srcDir = Resolve-Path (Join-Path $PSScriptRoot '..\src\android\appmeta')
$javaFile = Join-Path $srcDir 'JoeAppMeta.java'
$outDex = Join-Path $srcDir 'joe-appmeta.dex'
$androidJar = Join-Path $Sdk 'platforms\android-35\android.jar'
$d8 = Join-Path $Sdk 'build-tools\35.0.0\d8.bat'

$tmp = Join-Path $PSScriptRoot ("..\out\appmeta-" + [guid]::NewGuid().ToString('N').Substring(0,8))
New-Item -ItemType Directory -Path $tmp -Force | Out-Null
try {
    & "$JavaHome\bin\javac.exe" --release 11 -encoding UTF-8 -classpath $androidJar -d $tmp $javaFile
    if ($LASTEXITCODE -ne 0) { throw 'javac failed' }
    $classes = Get-ChildItem -Path $tmp -Recurse -Filter '*.class' | Select-Object -ExpandProperty FullName
    & $d8 --min-api 28 --output $tmp $classes
    if ($LASTEXITCODE -ne 0) { throw 'd8 failed' }
    Copy-Item -LiteralPath (Join-Path $tmp 'classes.dex') -Destination $outDex -Force
    Get-Item -LiteralPath $outDex | Select-Object FullName, Length
} finally {
    Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
}

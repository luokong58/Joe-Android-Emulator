param([Parameter(Mandatory)][string]$Sdk,[Parameter(Mandatory)][string]$JavaHome,
      [ValidatePattern('^dev\.joe\.emulator\.[a-z]+$')][string]$TestPackage='dev.joe.emulator.check')
$ErrorActionPreference='Stop'
$env:JAVA_HOME=$JavaHome
$env:Path="$JavaHome\bin;$env:Path"
$build=Join-Path $Sdk 'build-tools\35.0.0'
$stage=New-Item -ItemType Directory -Path (Join-Path $PSScriptRoot ("..\out\apk-"+[guid]::NewGuid().ToString("N").Substring(0,8)))
$manifest=Join-Path $PSScriptRoot '..\tests\fixtures\AndroidManifest.xml'
$apk=Join-Path $stage.FullName 'JoeCheck.apk'
$unsigned=Join-Path $stage.FullName 'unsigned.apk'
$keyStore=Join-Path $stage.FullName 'temporary-test-key.p12'
& "$build\aapt2.exe" link -I "$Sdk\platforms\android-35\android.jar" --manifest $manifest --rename-manifest-package $TestPackage -o $unsigned
if($LASTEXITCODE){throw 'APK link failed'}
$env:JOE_TEST_PW=[Guid]::NewGuid().ToString('N')
try{
 & "$JavaHome\bin\keytool.exe" -genkeypair -dname "CN=Joe Device Check" -keyalg RSA -keysize 2048 -validity 30 -alias joetest -keystore $keyStore -storepass:env JOE_TEST_PW -noprompt
 if($LASTEXITCODE){throw 'Key generation failed'}
 & "$build\apksigner.bat" sign --ks $keyStore --ks-pass env:JOE_TEST_PW --out $apk $unsigned
 if($LASTEXITCODE){throw 'APK signing failed'}
}finally{$env:JOE_TEST_PW=$null}
& "$build\apksigner.bat" verify --verbose $apk
if($LASTEXITCODE){throw 'APK signature invalid'}
& "$build\aapt2.exe" dump badging $apk | Select-Object -First 4
"Signed test APK: $apk"

# Build rồi chạy bộ test. Lọc theo tên: .\chay_test.ps1 PhanLoai
param([string]$Loc = "")

$ErrorActionPreference = "Stop"
$thuMuc = $PSScriptRoot
$vs = & "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -property installationPath
$msbuild = Join-Path $vs "MSBuild\Current\Bin\MSBuild.exe"

& $msbuild (Join-Path $thuMuc "YuyukoTests.vcxproj") /p:Configuration=Release /p:Platform=x64 /m /v:quiet /nologo
if ($LASTEXITCODE -ne 0) { Write-Host "BUILD LOI"; exit 3 }

# Test ghi tệp cạnh exe nên exe phải nằm trong tests\build, DLL chép từ thư mục dự án.
$build = Join-Path $thuMuc "build"
Get-ChildItem (Split-Path $thuMuc) -Filter *.dll |
    Where-Object { $_.Name -notlike "*-d-2.dll" } |
    Copy-Item -Destination $build -Force

$env:SFML_SILENT = "1"
& (Join-Path $build "yuyuko_tests.exe") $Loc
exit $LASTEXITCODE

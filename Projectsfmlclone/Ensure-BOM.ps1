param(
    [string]$TargetDir = $PSScriptRoot
)

if (-not (Test-Path $TargetDir)) {
    $TargetDir = "."
}

$files = Get-ChildItem -Path $TargetDir -Include *.cpp, *.hpp, *.h -Recurse -File

foreach ($f in $files) {
    $filePath = $f.FullName
    $bytes = [System.IO.File]::ReadAllBytes($filePath)
    
    $hasBom = ($bytes.Length -ge 3 -and $bytes[0] -eq 0xEF -and $bytes[1] -eq 0xBB -and $bytes[2] -eq 0xBF)
    $hasDoubleBom = ($bytes.Length -ge 6 -and $bytes[3] -eq 0xEF -and $bytes[4] -eq 0xBB -and $bytes[5] -eq 0xBF)
    
    if (-not $hasBom -or $hasDoubleBom) {
        Write-Host "Fixing UTF-8 BOM for $($f.Name)..."
        $text = [System.IO.File]::ReadAllText($filePath, [System.Text.Encoding]::UTF8)
        $utf8 = New-Object System.Text.UTF8Encoding $true
        [System.IO.File]::WriteAllText($filePath, $text, $utf8)
        Write-Host "BOM fixed for $($f.Name)."
    }
}

Write-Host "All C++ files UTF-8 BOM check complete."

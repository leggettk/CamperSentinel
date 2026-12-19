# Validate JavaScript embedded in WebServer.cpp.

$ErrorActionPreference = "Stop"

$sourceFile = Join-Path $PSScriptRoot "..\src\WebServer.cpp"

if (-not (Get-Command node -ErrorAction SilentlyContinue)) {
    Write-Host "ERROR: Node.js is not available." -ForegroundColor Red
    exit 1
}

$source = Get-Content $sourceFile -Raw

$scripts = [regex]::Matches(
    $source,
    '(?is)<script\b[^>]*>(.*?)</script>'
)

$pageNames = @(
    "Main Dashboard",
    "OTA Firmware Update",
    "Remote Diagnostic Console"
)

Write-Host ""
Write-Host "=== VE.Bus Bridge JavaScript Validation ==="
Write-Host "Found $($scripts.Count) JavaScript blocks"
Write-Host ""

if ($scripts.Count -ne $pageNames.Count) {
    Write-Host "ERROR: Unexpected number of JavaScript blocks." `
        -ForegroundColor Red
    exit 1
}

$failed = $false

for ($i = 0; $i -lt $scripts.Count; $i++) {

    $file = Join-Path $env:TEMP "vebus-script-$([guid]::NewGuid()).js"

    try {
        Set-Content -Path $file `
            -Value $scripts[$i].Groups[1].Value `
            -Encoding UTF8

        Write-Host "Checking $($pageNames[$i])..."

        node --check $file

        if ($LASTEXITCODE -ne 0) {
            $failed = $true
            Write-Host "FAILED" -ForegroundColor Red
        }
        else {
            Write-Host "PASSED" -ForegroundColor Green
        }
    }
    finally {
        Remove-Item $file -ErrorAction SilentlyContinue
    }
}

Write-Host ""

if ($failed) {
    Write-Host "JavaScript validation FAILED" -ForegroundColor Red
    exit 1
}

Write-Host "All JavaScript checks PASSED" -ForegroundColor Green
exit 0
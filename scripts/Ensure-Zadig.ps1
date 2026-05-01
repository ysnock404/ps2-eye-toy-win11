param(
    [switch]$Open
)

$ErrorActionPreference = "Stop"

$Root = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$ZadigDir = Join-Path $Root "tools\portable-build"
$Zadig = Join-Path $ZadigDir "zadig-2.9.exe"
$ZadigUrl = "https://github.com/pbatard/libwdi/releases/download/v1.5.1/zadig-2.9.exe"
$ExpectedSha256 = "4ECAA95DF3DA3621486A043AEF8B3050B8BAFE7C901402871E816229EF82039B"

function Test-ZadigHash {
    param([string]$Path)

    if (-not (Test-Path $Path)) {
        return $false
    }

    $hash = (Get-FileHash -Algorithm SHA256 -LiteralPath $Path).Hash
    return $hash -ieq $ExpectedSha256
}

New-Item -ItemType Directory -Force -Path $ZadigDir | Out-Null

if (Test-Path $Zadig) {
    if (-not (Test-ZadigHash -Path $Zadig)) {
        throw "Existing Zadig has an unexpected SHA-256 hash. Delete it and run install.bat again: $Zadig"
    }
} else {
    Write-Host "Downloading Zadig 2.9 from the official libwdi GitHub release..."
    Write-Host $ZadigUrl
    Invoke-WebRequest -Uri $ZadigUrl -OutFile $Zadig -UseBasicParsing

    if (-not (Test-ZadigHash -Path $Zadig)) {
        Remove-Item -LiteralPath $Zadig -Force -ErrorAction SilentlyContinue
        throw "Downloaded Zadig SHA-256 verification failed."
    }

    Unblock-File -LiteralPath $Zadig -ErrorAction SilentlyContinue
}

if ($Open) {
    Start-Process -FilePath $Zadig
}

Write-Output $Zadig

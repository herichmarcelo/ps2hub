param(
    [ValidateSet("debug", "release", "clean", "clean_all")]
    [string]$Target = "debug",
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$ExtraArgs
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot

Push-Location $root

try {
    # Garante a existência do diretório debug/
    $debugDir = Join-Path $root "debug"
    if (-not (Test-Path $debugDir)) {
        New-Item -ItemType Directory -Path $debugDir -Force | Out-Null
    }

    Write-Host "Iniciando compilação do PS2 HUB [$Target]..." -ForegroundColor Cyan

    docker run --rm `
        -v "${PWD}:/src" `
        -w /src `
        ps2hub-builder `
        make $Target @ExtraArgs

    if ($LASTEXITCODE -ne 0) {
        throw "Erro ao compilar PS2 HUB."
    }

    if ($Target -eq "clean" -or $Target -eq "clean_all") {
        Write-Host "Limpeza concluída com sucesso!" -ForegroundColor Green
        return
    }

    # Se gerou launcher.elf ou boot.elf solto na raiz, limpa
    $rootElf = Join-Path $root "launcher.elf"
    if (Test-Path $rootElf) { Remove-Item -Path $rootElf -Force -ErrorAction SilentlyContinue }
    $rootBootElf = Join-Path $root "boot.elf"
    if (Test-Path $rootBootElf) { Remove-Item -Path $rootBootElf -Force -ErrorAction SilentlyContinue }

    if ($Target -eq "release") {
        $version = (Get-Content (Join-Path $root "VERSION") -Raw).Trim()
        $releaseDir = Join-Path $root "Release\$version"
        Write-Host "Release $version gerada com sucesso em: $releaseDir" -ForegroundColor Green
    } else {
        $targetElf = Join-Path $debugDir "launcher.elf"
        if (Test-Path $targetElf) {
            $elfSize = (Get-Item $targetElf).Length
            Write-Host "PS2 HUB Debug compilado com sucesso dentro da pasta debug/!" -ForegroundColor Green
            Write-Host "Binário final: $targetElf ($([math]::Round($elfSize/1KB, 1)) KB)" -ForegroundColor Green
        }
    }
}
finally {
    Pop-Location
}

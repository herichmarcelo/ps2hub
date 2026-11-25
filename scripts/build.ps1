param(
    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$MakeArgs
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot

Push-Location $root

try {
    # Garante a existência do diretório compilado/
    $compiladoDir = Join-Path $root "compilado"
    if (-not (Test-Path $compiladoDir)) {
        New-Item -ItemType Directory -Path $compiladoDir -Force | Out-Null
    }

    Write-Host "Iniciando compilação do PS2 HUB com BDM (Block Device Manager)..." -ForegroundColor Cyan

    docker run --rm `
        -v "${PWD}:/src" `
        -w /src `
        ps2hub-builder `
        make @MakeArgs

    if ($LASTEXITCODE -ne 0) {
        throw "Erro ao compilar PS2 HUB."
    }

    if ($MakeArgs -contains "clean") {
        Write-Host "Limpeza concluída com sucesso!" -ForegroundColor Green
        return
    }

    $rootElf = Join-Path $root "launcher.elf"
    $targetElf = Join-Path $compiladoDir "launcher.elf"
    $rootBootElf = Join-Path $root "boot.elf"
    $bootDir = Join-Path $compiladoDir "BOOT"
    $targetBootElf = Join-Path $bootDir "BOOT.ELF"

    if (-not (Test-Path $bootDir)) {
        New-Item -ItemType Directory -Path $bootDir -Force | Out-Null
    }

    # Se gerou boot.elf na raiz, move/copia para compilado/BOOT/BOOT.ELF
    if (Test-Path $rootBootElf) {
        Copy-Item -Path $rootBootElf -Destination $targetBootElf -Force
        Remove-Item -Path $rootBootElf -Force -ErrorAction SilentlyContinue
    }

    # Se gerou na raiz, move/copia para compilado/ e remove o arquivo solto da raiz
    if (Test-Path $rootElf) {
        Copy-Item -Path $rootElf -Destination $targetElf -Force
        Remove-Item -Path $rootElf -Force -ErrorAction SilentlyContinue
    }

    if (Test-Path $targetElf) {
        $elfSize = (Get-Item $targetElf).Length
        Write-Host "PS2 HUB compilado com sucesso dentro da pasta compilado!" -ForegroundColor Green
        Write-Host "Binário final: $targetElf ($([math]::Round($elfSize/1KB, 1)) KB)" -ForegroundColor Green

        if (Test-Path $targetBootElf) {
            $bootSize = (Get-Item $targetBootElf).Length
            Write-Host "Boot forwarder MC: $targetBootElf ($([math]::Round($bootSize/1KB, 1)) KB)" -ForegroundColor Cyan
        }
    } else {
        throw "Arquivo compilado/launcher.elf não foi encontrado."
    }
}
finally {
    Pop-Location
}

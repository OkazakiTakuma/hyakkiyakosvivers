$ErrorActionPreference = 'Stop'
$repoRoot = Split-Path -Parent $PSScriptRoot

function Get-Python3Version {
    foreach ($name in @('py.exe', 'python.exe', 'python3.exe')) {
        $arguments = @('--version')
        if ($name -eq 'py.exe') { $arguments = @('-3', '--version') }

        foreach ($command in (Get-Command $name -CommandType Application -All -ErrorAction SilentlyContinue)) {
            try {
                $version = & $command.Source @arguments 2>$null
                if ($LASTEXITCODE -eq 0 -and $version -match '^Python 3\.') { return $version }
            } catch {
                # An unusable Windows Store alias should not prevent trying another launcher.
                continue
            }
        }
    }
}

try {
    Write-Host '[1/3] Checking Python and Git...'
    $pythonVersion = Get-Python3Version
    $git = Get-Command git.exe -CommandType Application -ErrorAction SilentlyContinue | Select-Object -First 1
    $gitVersion = $null
    if ($git) {
        $gitVersion = & $git.Source --version
        if ($LASTEXITCODE -ne 0) { $gitVersion = $null }
    }
    $missingTools = @()
    if ($pythonVersion) { Write-Host $pythonVersion } else { $missingTools += 'Python 3' }
    if ($gitVersion) { Write-Host $gitVersion } else { $missingTools += 'Git for Windows' }
    if ($missingTools.Count) {
        throw "Install or add to PATH, then rerun setup.cmd: $($missingTools -join ', ')"
    }

    Write-Host '[2/3] Checking bundled dependencies and build tools...'
    $requiredFiles = @(
        'project\CG2_DirectX.sln'
        'project\externals\assimp\include\assimp\Importer.hpp'
        'project\externals\assimp\lib\Debug\assimp-vc143-mdd.lib'
        'project\externals\DirectXTex\DirectXTex_Desktop_2019_Win10.vcxproj'
        'project\externals\nlohmann\json.hpp'
        'imgui\imgui.vcxproj'
    )
    $missingFiles = $requiredFiles | Where-Object {
        -not (Test-Path -LiteralPath (Join-Path $repoRoot $_) -PathType Leaf)
    }
    if ($missingFiles) {
        throw "Get a complete copy of the repository. Missing files: $($missingFiles -join ', ')"
    }

    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    $msbuild = $null
    if (Test-Path -LiteralPath $vswhere -PathType Leaf) {
        $msbuild = & $vswhere -latest -products '*' -version '[18.0,)' `
            -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 `
            -find 'MSBuild\Current\Bin\amd64\MSBuild.exe' | Select-Object -First 1
    }
    if (-not $msbuild) {
        throw 'Install Visual Studio 2026 or its Build Tools with Desktop development with C++ and a Windows SDK.'
    }

    Write-Host '[3/3] Building Debug x64 and preparing dependencies...'
    & $msbuild (Join-Path $repoRoot 'project\CG2_DirectX.sln') `
        /p:Configuration=Debug /p:Platform=x64 /nologo /verbosity:minimal
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

    Write-Host "Setup complete: $(Join-Path $repoRoot 'generated\Outputs\Debug')"
} catch {
    [Console]::Error.WriteLine($_.Exception.Message)
    exit 1
}

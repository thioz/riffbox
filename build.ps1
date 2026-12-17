param([ValidateSet('Debug','Release')][string]$Configuration='Release')
$ErrorActionPreference='Stop'
$vswhere="${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (!(Test-Path $vswhere)) { throw 'Install VS 2022 Build Tools with Desktop development with C++.' }
$vs=& $vswhere -latest -products '*' -version '[17.0,18.0)' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$vs) { throw 'Missing Visual Studio 2022 x64 C++ toolset.' }
$env:Path="$vs\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin;$env:ProgramFiles\Git\cmd;$env:SystemRoot\System32;$env:SystemRoot;$env:Path"
Get-Command git.exe,cmake.exe | Select-Object Source
$dir=Join-Path $PSScriptRoot 'build\local'
& cmake.exe -S $PSScriptRoot -B $dir -G 'Visual Studio 17 2022' -A x64
if ($LASTEXITCODE) { throw 'CMake configuration failed.' }
& cmake.exe --build $dir --config $Configuration --target RiffboxPackage --parallel 2
if ($LASTEXITCODE) { throw 'Build, test or packaging failed.' }
$bundle = Join-Path $dir "Riffbox_artefacts\$Configuration\VST3\Riffbox.vst3"
$destination = 'C:\Program Files\Common Files\VST3'
New-Item -ItemType Directory -Path $destination -Force | Out-Null
Copy-Item -LiteralPath $bundle -Destination $destination -Recurse -Force
$installed = Join-Path $destination 'Riffbox.vst3'
foreach ($file in Get-ChildItem -LiteralPath $bundle -File -Recurse) {
    $target = Join-Path $installed $file.FullName.Substring($bundle.Length + 1)
    if ((Get-FileHash -LiteralPath $file.FullName).Hash -ne (Get-FileHash -LiteralPath $target).Hash) {
        throw "Installed file verification failed: $target"
    }
}
Write-Host "Installed and verified $installed"
Get-ChildItem "$dir\packages" -Filter "*-$Configuration-*.zip" | Sort-Object LastWriteTime -Descending | Select-Object -First 1 -ExpandProperty FullName

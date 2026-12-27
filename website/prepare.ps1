$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$target = Join-Path $PSScriptRoot 'product'
New-Item -ItemType Directory -Path $target -Force | Out-Null
$archive = Join-Path $root 'out/ENTRELIS-Windows-x64.zip'
if (!(Test-Path $archive)) { throw 'Package the Windows build first. See README.md.' }
foreach ($view in 'studio','playground','network-center','decompression') {
    Copy-Item -LiteralPath "$root/docs/images/$view-dark.png" -Destination $target
}
Copy-Item -LiteralPath "$root/docs/media/entrelis-demo.mp4","$root/docs/QuickStart.txt",$archive -Destination $target
$hash = (Get-FileHash $archive).Hash.ToLowerInvariant()
"$hash  ENTRELIS-Windows-x64.zip" | Set-Content "$target/SHA256.txt" -Encoding ascii

# Only the static site and its public download files belong on the host.
$publish = Join-Path $root 'dist/entrelis-site'
New-Item -ItemType Directory -Path $publish -Force | Out-Null
foreach ($item in 'index.html','style.css','codec.js','site.js','assets','product') {
    Copy-Item -LiteralPath "$PSScriptRoot/$item" -Destination $publish -Recurse -Force
}
Write-Output "Static site ready at $publish"

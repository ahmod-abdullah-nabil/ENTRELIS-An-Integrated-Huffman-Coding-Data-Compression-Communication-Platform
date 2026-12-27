param([switch]$RefreshDownload)

$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot
$target = Join-Path $PSScriptRoot 'product'
New-Item -ItemType Directory -Path $target -Force | Out-Null
$name = 'ENTRELIS-Windows-x64.zip'
$archive = Join-Path $target $name
if ($RefreshDownload) {
    Copy-Item -LiteralPath "$root/out/$name" -Destination $archive
}
$hash = (Get-FileHash $archive -Algorithm SHA256).Hash.ToLowerInvariant()
$entry = "$hash  $name"
if ($RefreshDownload) {
    $entry | Set-Content "$target/SHA256.txt" -Encoding ascii
} elseif ((Get-Content "$target/SHA256.txt" -Raw).Trim() -ne $entry) {
    throw 'Windows download checksum mismatch. Check the package before publishing.'
}
foreach ($view in 'studio','playground','network-center','decompression') {
    Copy-Item -LiteralPath "$root/docs/images/$view-dark.png" -Destination $target
}
Copy-Item -LiteralPath "$root/docs/media/entrelis-demo.mp4","$root/docs/QuickStart.txt" -Destination $target

# Only the static site and its public download files belong on the host.
$publish = Join-Path $root 'dist/entrelis-site'
New-Item -ItemType Directory -Path $publish -Force | Out-Null
foreach ($item in 'index.html','style.css','codec.js','site.js','assets','product') {
    Copy-Item -LiteralPath "$PSScriptRoot/$item" -Destination $publish -Recurse -Force
}
Write-Output "Static site ready at $publish"

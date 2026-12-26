param([string]$Ffmpeg = 'ffmpeg')
$ErrorActionPreference = 'Stop'

# Run in the capture directory. Each frame comes from the Qt station at 100% scale.
if (!(Test-Path frames/studio.png) -or !(Test-Path screens/network-demo.png)) {
    throw 'Generate the Qt captures first and run this script from their parent directory.'
}
function Invoke-Encoder {
    & $Ffmpeg -v error -y @args
    if ($LASTEXITCODE -ne 0) { throw 'FFmpeg could not assemble the recording.' }
}
function Add-Dialog($background, $popup, $name) {
    Invoke-Encoder -i "frames/$background.png" -i "$popup.png" -filter_complex 'drawbox=color=0x03111c@0.68:t=fill[bg];[bg][1:v]overlay=(W-w)/2:(H-h)/2:format=rgb' '-frames:v' 1 "frames/$name.png"
}
Add-Dialog lightStudio frames/open-file pick
Add-Dialog lightStudio frames/open-file-filter filtered
Add-Dialog decoder frames/open-archive-filter archive
Add-Dialog hex screens/replace-dark replace

$list = [System.Collections.Generic.List[string]]::new()
$captions = [System.Collections.Generic.List[string]]::new()
$script:frame = 0
function Add-Shot($name, $frames) {
    $list.Add("file '$name.png'")
    $list.Add('duration ' + ($frames / 25).ToString('F2', [CultureInfo]::InvariantCulture))
    $script:frame += $frames
}
function Get-Time($frame) {
    $t = [TimeSpan]::FromMilliseconds(40 * $frame)
    return $t.ToString('h\:mm\:ss\.ff')
}
function Add-Caption($section, $line) {
    $range = "$(Get-Time $script:start),$(Get-Time $script:frame)"
    $captions.Add("Dialogue: 0,$range,Section,,0,0,0,,$section")
    $captions.Add("Dialogue: 0,$range,Guide,,0,0,0,,$line")
    $script:start = $script:frame
}
$script:start = 0
Add-Shot studio 100
Add-Caption '01    COMPRESSION STUDIO' 'Follow 600 bytes from a frequency table to a packed Huffman stream.'
Add-Shot codebook 100
Add-Caption '02    CODEBOOK' 'B occurs 100 times. At 3 bits each, it accounts for 300 of the 1,400 payload bits.'
Add-Shot merge0 40
foreach ($i in 1..5) { foreach ($j in 0..29) { Add-Shot "rise$i-$j" 1 } }
Add-Caption '03    TREE CONSTRUCTION' 'Join the two smallest counts. Return their sum to the queue and repeat.'
Add-Shot merge6 85
Add-Caption '03    TREE CONSTRUCTION' 'The merges determine code lengths. The canonical tree assigns the bits.'
foreach ($i in 1..11) { Add-Shot "text$i" 5 }
foreach ($i in 1..3) {
    foreach ($j in 0..29) { Add-Shot "trace$i-$j" 1 }
    Add-Shot "byte$i" 5
}
Add-Caption '04    PLAYGROUND' 'Read the gold bit. Go left for 0 and right for 1 until you reach a letter.'
Add-Shot abba 60
Add-Shot edited 80
Add-Caption '04    PLAYGROUND' 'ABBA encodes as 0110. Change the bits to 101 and the decoded text becomes BAB.'
Add-Shot lightStudio 25
Add-Shot pick 50
Add-Shot filtered 50
Add-Caption '05    OPEN FILE' 'Press Ctrl+F to filter the current folder. Select station-letter.txt.'
Add-Shot analyzed 70
Add-Shot encoded 80
Add-Caption '06    ENCODE' 'Build the tree, then encode the letter. Its 1,372 bytes fit in an 830-byte archive.'
Add-Shot letter-codes 65
Add-Shot inspector 85
Add-Caption '06    ENCODE' 'The 35 symbols use 5,872 bits. The archive holds 734 payload bytes and a 96-byte header.'
Add-Shot decoder 20
Add-Shot archive 55
Add-Shot restored 100
Add-Caption '07    DECOMPRESSION' 'Open the .huf file on its own. Check the verified size and preview the restored text.'
Add-Shot hex 45
Add-Shot replace 70
Add-Shot saved 35
Add-Caption '07    DECOMPRESSION' 'Save .bin writes every decoded byte. Confirm the destination before replacing a file.'
Add-Shot '../screens/network-demo' 125
Add-Caption '08    NETWORK CENTER' 'Send the archive over TCP. The other station verifies it and can save either file.'
$list.Add("file '../screens/network-demo.png'")
$list | Set-Content frames/timeline.ffconcat -Encoding ascii
@'
[Script Info]
ScriptType: v4.00+
PlayResX: 1440
PlayResY: 976
[V4+ Styles]
Format: Name, Fontname, Fontsize, PrimaryColour, SecondaryColour, OutlineColour, BackColour, Bold, Italic, Underline, StrikeOut, ScaleX, ScaleY, Spacing, Angle, BorderStyle, Outline, Shadow, Alignment, MarginL, MarginR, MarginV, Encoding
Style: Section,Segoe UI,21,&H00C4EB6B,0,0,0,-1,0,0,0,100,100,1.2,0,1,0,0,1,34,30,57,1
Style: Guide,Segoe UI,32,&H00FFF8ED,0,0,0,0,0,0,0,100,100,0,0,1,0,0,1,33,30,14,1
[Events]
Format: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text
'@ | Set-Content captions.ass -Encoding ascii
$captions | Add-Content captions.ass -Encoding ascii
$filters = "[0:v]fps=25,setsar=1,pad=1440:976:0:0:0x081723,ass=captions.ass[base];color=c=0x6bebc4:s=1440x4:r=25[bar];[base][bar]overlay=x='-W+W*n/$frame':y=874:shortest=1:format=auto,format=yuv420p"
Invoke-Encoder -f concat -safe 0 -i frames/timeline.ffconcat -filter_complex $filters '-frames:v' $frame '-c:v' libx264 -preset medium -crf 15 -threads 6 -movflags +faststart -metadata 'title=ENTRELIS | From bytes to bits and back' entrelis-demo.mp4
Write-Output "$frame frames at 25 fps ($($frame / 25) seconds)"

# The inline preview begins with the first merge and ends on the canonical tree.
$preview = 'fps=25/2,crop=1440:874:0:0,scale=960:-2:flags=lanczos,split[s][p];[p]palettegen=stats_mode=diff[pal];[s][pal]paletteuse=dither=bayer:bayer_scale=3:diff_mode=rectangle'
Invoke-Encoder -ss 9.6 -t 7.6 -i entrelis-demo.mp4 -filter_complex $preview -loop 0 tree-construction.gif

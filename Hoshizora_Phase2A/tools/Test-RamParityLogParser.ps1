param()
$ErrorActionPreference='Stop'
$root=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$parser=Join-Path $PSScriptRoot 'Analyze-RamParityTrace.ps1'
$synthetic=Join-Path $root 'tests\fixtures\BETA12_RAM_R1_SYNTHETIC_TRACE.log'
$beta11=Join-Path $root 'report\evidence\BETA11_LATEST_SDK_TRACE.log'
foreach($file in @($parser,$synthetic,$beta11)){if(!(Test-Path -LiteralPath $file)){throw "Required offline fixture is missing: $file"}}
$syntheticOutput=@(& $parser -Path $synthetic -Stage R1 -OpticalResult FAIL)
if($syntheticOutput -notcontains 'readCount (first/latest writerReads): 0/30'){throw 'Synthetic fixture did not report the first and last bridge read counts.'}
if(!($syntheticOutput -match 'p01=\[255,0,0\]')){throw 'Synthetic fixture did not report the sampled red RAM pixel.'}
if(!($syntheticOutput -match 'R1 FAIL với reads>0: §5\.3 cần kết quả R2')){throw 'Synthetic R1 failure with reads did not defer the decision to R2.'}
if(!($syntheticOutput -match 'iGameSpaceCalc\.vendor\.dll: OBSERVED loaded')){throw 'Synthetic fixture did not identify the loaded vendor-named module.'}
if(!($syntheticOutput -match 'S1_CTIIO_BEFORE_INIT state=4')){throw 'Synthetic fixture did not report CTIIO before init.'}
if(!($syntheticOutput -match 'S1_CTIIO_AFTER_INIT state=4')){throw 'Synthetic fixture did not report CTIIO after init.'}
if(!($syntheticOutput -match 'OFF submit begin')){throw 'Synthetic fixture did not expose the OFF dispatch time.'}
if(!($syntheticOutput -match 'park-uninit-begin')){throw 'Synthetic fixture did not expose the park time.'}
if(!($syntheticOutput -match 'SESSION_RELEASE_REQUEST')){throw 'Synthetic fixture did not expose the release time.'}
$passOutput=@(& $parser -Path $synthetic -Stage R1 -OpticalResult PASS)
if(!($passOutput -match 'R1 PASS: H1')){throw 'Owner-provided optical PASS was not mapped to the §5.3 R1 branch.'}
$beta11Output=@(& $parser -Path $beta11 -Stage R1 -OpticalResult FAIL)
if($beta11Output -notcontains 'readCount (writerReads): UNAVAILABLE'){throw 'Beta 11 trace missing counters was incorrectly treated as zero or present.'}
if($beta11Output -notcontains 'Pixel samples: UNAVAILABLE (no SDK_SAMPLE record)'){throw 'Beta 11 missing pixel samples were not reported as unavailable.'}
if(!($beta11Output -match 'R1 optical FAIL nhưng readCount không có')){throw 'Beta 11 optical failure without readCount was incorrectly classified as H2.'}
if(!($beta11Output -match '15078 ms')){throw 'Beta 11 raw trace parser failed to expose the 15.078-second correlation.'}
Write-Output 'PASS: synthetic trace parsed sample/read/pixel/submit/park/OFF/release/module hash/CTIIO fields and §5.3 owner-input decisions.'
Write-Output 'PASS: Beta 11 trace reports missing counters/pixels/hashes/CTIIO as unavailable and does not infer readCount=0 or optical status.'
Write-Output 'Scope: offline file parsing only; no SDK, hardware, service-control, HID, SMBus, or CTIIO operation.'

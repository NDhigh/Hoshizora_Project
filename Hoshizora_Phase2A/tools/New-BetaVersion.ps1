param([Parameter(Mandatory)][string]$Reason)
# Use after owner testing requests another beta. Never rename or overwrite evidence.
$ErrorActionPreference='Stop'
$source=Split-Path $PSScriptRoot -Parent
$parent=Split-Path $source -Parent
$versions=@(Get-ChildItem -LiteralPath $parent -Directory | Where-Object Name -Match '^beta_version_(\d+)$' | ForEach-Object {[int]$_.Name.Substring(13)})
$next=1;if($versions.Count){$next=($versions|Measure-Object -Maximum).Maximum+1}
$target=Join-Path $parent "beta_version_$next"
if(Test-Path -LiteralPath $target){throw 'Next beta already exists'}
New-Item -ItemType Directory -Path $target | Out-Null
foreach($name in @('src','tests','tools','assets','installer','docs')){if(Test-Path -LiteralPath (Join-Path $source $name)){Copy-Item -LiteralPath (Join-Path $source $name) -Destination (Join-Path $target $name) -Recurse}}
foreach($name in @('README.md','THIRD_PARTY_NOTICES.md','HOSHIZORA_MASTER_DEVELOPMENT_DIRECTIVE.md')){if(Test-Path -LiteralPath (Join-Path $source $name)){Copy-Item -LiteralPath (Join-Path $source $name) -Destination (Join-Path $target $name)}}
foreach($name in @('report','reports','dist','baseline')){New-Item -ItemType Directory -Path (Join-Path $target $name)|Out-Null}
[ordered]@{createdUtc=[DateTime]::UtcNow.ToString('o');previousBeta=$source;reason=$Reason;version=$next;status='source copied; not built or verified';branding='owner approval pending'} | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $target 'report\BETA_ORIGIN.json') -Encoding utf8
Write-Output "Created $target. Update development binary version, build and verify before handing it off. No Release files changed."

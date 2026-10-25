param(
	[ValidateSet("configured", "basic_dropbox", "advanced_dropbox", "latest_dropbox")]
	[string]$Model = "configured",
	[hashtable]$Overrides = @{},
	[switch]$ShowDisabled
)

$ErrorActionPreference = "Stop"
$configPath = Join-Path $PSScriptRoot "feature_macros.h"
if (-not (Test-Path -LiteralPath $configPath)) {
	throw "Feature configuration not found: $configPath"
}

$config = Get-Content -LiteralPath $configPath -Raw
$modelValues = @{}
foreach ($match in [regex]::Matches(
	$config, '(?m)^#define\s+(DROPBOX_MODEL_[A-Z0-9_]+)\s+(\d+)'
)) {
	$modelValues[$match.Groups[1].Value] = $match.Groups[2].Value
}
if ($modelValues.Count -eq 0) {
	throw "Could not read model identifiers from feature_macros.h"
}

$configuredMatch = [regex]::Match(
	$config,
	'(?ms)^#ifndef\s+DROPBOX_MODEL\s*\r?\n#define\s+DROPBOX_MODEL\s+(\w+)'
)
if ($Model -eq "configured") {
	if (-not $configuredMatch.Success) {
		throw "Could not determine the default model from feature_macros.h"
	}
	$modelMacro = $configuredMatch.Groups[1].Value
} else {
	$modelMacro = "DROPBOX_MODEL_$($Model.ToUpperInvariant())"
}

if (-not $modelValues.ContainsKey($modelMacro)) {
	throw "Unknown model: $Model"
}
$modelValue = $modelValues[$modelMacro]
$modelName = ($modelMacro -replace '^DROPBOX_MODEL_', '').ToLowerInvariant()
$profilePath = Join-Path $PSScriptRoot "$modelName.h"
if (-not (Test-Path -LiteralPath $profilePath)) {
	throw "Feature profile not found: $profilePath"
}
$profile = Get-Content -LiteralPath $profilePath -Raw

$features = @{}
$featurePattern = '(?m)^#ifndef\s+(DROPBOX_FEATURE_[A-Z0-9_]+)\s*\r?\n#define\s+\1\s+([01])\s*$'
foreach ($match in [regex]::Matches($profile, $featurePattern)) {
	$features[$match.Groups[1].Value] = [int]$match.Groups[2].Value
}
if ($features.Count -eq 0) {
	throw "No feature definitions found for model '$Model'"
}

foreach ($name in $Overrides.Keys) {
	$featureName = [string]$name
	if (-not $featureName.StartsWith("DROPBOX_FEATURE_")) {
		$featureName = "DROPBOX_FEATURE_$featureName"
	}
	if (-not $features.ContainsKey($featureName)) {
		throw "Unknown feature override: $name"
	}
	$value = [string]$Overrides[$name]
	if ($value -notin @("0", "1")) {
		throw "Feature override '$name' must be 0 or 1"
	}
	$features[$featureName] = [int]$value
}

Write-Output "$modelName (model value $modelValue)"
Write-Output "Enabled features:"
$enabled = @($features.Keys | Where-Object { $features[$_] -eq 1 } | Sort-Object)
if ($enabled.Count -eq 0) {
	Write-Output "`t(none)"
} else {
	foreach ($feature in $enabled) {
		Write-Output "`t$($feature -replace '^DROPBOX_FEATURE_', '')"
	}
}

if ($ShowDisabled) {
	Write-Output "Disabled features:"
	$disabled = @($features.Keys | Where-Object { $features[$_] -eq 0 } | Sort-Object)
	if ($disabled.Count -eq 0) {
		Write-Output "`t(none)"
	} else {
		foreach ($feature in $disabled) {
			Write-Output "`t$($feature -replace '^DROPBOX_FEATURE_', '')"
		}
	}
}

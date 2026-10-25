<#
.SYNOPSIS
Lists enabled features for a Dropbox product profile.

.DESCRIPTION
Product profiles are discovered from DROPBOX_MODEL_* identifiers in
include/feature_macros.h. Each model must have a matching
models/<model_name>.h profile file.
Use -Model to select a product, or leave it as "configured" to use the
default model from feature_macros.h.

.PARAMETER Model
Product model name, such as basic_dropbox, advanced_dropbox, or latest_dropbox.
Any model with a matching profile file is supported. Defaults to "configured".

.PARAMETER Overrides
Optional feature values to override for this listing. Values must be 0 or 1.
Feature names may include or omit the DROPBOX_FEATURE_ prefix.

.PARAMETER ShowDisabled
Also list features that are disabled.

.PARAMETER ListModels
List all product models with matching profile files.

.PARAMETER Help
Display this help text.

.EXAMPLE
.\test\list_features.ps1
Lists features for the model configured in feature_macros.h.

.EXAMPLE
.\test\list_features.ps1 -Model advanced_dropbox -ShowDisabled
Lists enabled and disabled features for advanced_dropbox.

.EXAMPLE
.\test\list_features.ps1 -Model latest_dropbox -Overrides @{ WIFI = 0 }
Lists latest_dropbox features with WIFI overridden to disabled.

.EXAMPLE
.\test\list_features.ps1 -ListModels
Lists all available product models.

.EXAMPLE
Get-Help .\test\list_features.ps1 -Full
Displays the full script help.
#>

param(
	[string]$Model = "configured",
	[hashtable]$Overrides = @{},
	[switch]$ShowDisabled,
	[switch]$ListModels,
	[switch]$Help
)

if ($Help) {
	Get-Help $PSCommandPath -Full
	return
}

$ErrorActionPreference = "Stop"
$projectRoot = Split-Path -Parent $PSScriptRoot
$includePath = Join-Path $projectRoot "include"
$configPath = Join-Path $includePath "feature_macros.h"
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
	throw "Could not read model identifiers from $configPath"
}

$availableModels = @{}
foreach ($modelMacro in $modelValues.Keys) {
	$modelName = ($modelMacro -replace '^DROPBOX_MODEL_', '').ToLowerInvariant()
	$profilePath = Join-Path (Join-Path $projectRoot "models") "$modelName.h"
	if (Test-Path -LiteralPath $profilePath) {
		$availableModels[$modelName] = @{
			Macro = $modelMacro
			Value = $modelValues[$modelMacro]
			ProfilePath = $profilePath
		}
	}
}
if ($availableModels.Count -eq 0) {
	throw "No product profiles matching model identifiers were found under models/"
}

if ($ListModels) {
	foreach ($modelName in ($availableModels.Keys | Sort-Object)) {
		Write-Output "$modelName (model value $($availableModels[$modelName].Value))"
	}
	return
}

$configuredMatch = [regex]::Match(
	$config,
	'(?ms)^#ifndef\s+DROPBOX_MODEL\s*\r?\n#define\s+DROPBOX_MODEL\s+(\w+)'
)
if ($Model -eq "configured") {
	if (-not $configuredMatch.Success) {
		throw "Could not determine the default model from $configPath"
	}
	$modelMacro = $configuredMatch.Groups[1].Value
	$modelName = ($modelMacro -replace '^DROPBOX_MODEL_', '').ToLowerInvariant()
} else {
	$modelName = $Model.ToLowerInvariant()
}

if (-not $availableModels.ContainsKey($modelName)) {
	$modelChoices = ($availableModels.Keys | Sort-Object) -join ", "
	throw "Unknown or unavailable product '$Model'. Available products: $modelChoices"
}
$modelMacro = $availableModels[$modelName].Macro
$modelValue = $availableModels[$modelName].Value
$profilePath = $availableModels[$modelName].ProfilePath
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

param(
	[ValidateSet("configured", "loom", "simulation")]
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
$loomValueMatch = [regex]::Match(
	$config, '(?m)^#define\s+DROPBOX_MODEL_LOOM_ENGINE\s+(\d+)'
)
$simulationValueMatch = [regex]::Match(
	$config, '(?m)^#define\s+DROPBOX_MODEL_SIMULATION\s+(\d+)'
)
if (-not $loomValueMatch.Success -or -not $simulationValueMatch.Success) {
	throw "Could not read model identifiers from feature_macros.h"
}

$loomValue = $loomValueMatch.Groups[1].Value
$simulationValue = $simulationValueMatch.Groups[1].Value
$configuredMatch = [regex]::Match(
	$config,
	'(?ms)^#ifndef\s+DROPBOX_MODEL\s*\r?\n#define\s+DROPBOX_MODEL\s+(\w+)'
)
if ($Model -eq "configured") {
	if (-not $configuredMatch.Success) {
		throw "Could not determine the default model from feature_macros.h"
	}
	$Model = switch ($configuredMatch.Groups[1].Value) {
		"DROPBOX_MODEL_LOOM_ENGINE" { "loom" }
		"DROPBOX_MODEL_SIMULATION" { "simulation" }
		default { throw "Unsupported configured model: $($_)" }
	}
}

$profilePattern = '(?ms)^#if\s+DROPBOX_MODEL\s*==\s*DROPBOX_MODEL_LOOM_ENGINE\s*\r?\n(.*?)^#elif\s+DROPBOX_MODEL\s*==\s*DROPBOX_MODEL_SIMULATION\s*\r?\n(.*?)^#else'
$profileMatch = [regex]::Match($config, $profilePattern)
if (-not $profileMatch.Success) {
	throw "Could not find model feature profiles in feature_macros.h"
}

if ($Model -eq "loom") {
	$modelName = "TilT LOOM ENGINE"
	$modelValue = $loomValue
	$profile = $profileMatch.Groups[1].Value
} else {
	$modelName = "TilT LOOM SIMULATION"
	$modelValue = $simulationValue
	$profile = $profileMatch.Groups[2].Value
}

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

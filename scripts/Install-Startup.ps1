param(
    [string]$ExePath,
    [switch]$Uninstall
)

$startupFolder = [Environment]::GetFolderPath('Startup')
$shortcutPath = Join-Path $startupFolder 'Zoom Pan Autocad.lnk'

if ($Uninstall) {
    if (Test-Path $shortcutPath) {
        Remove-Item $shortcutPath -Force
        Write-Host "Raccourci de démarrage supprimé : $shortcutPath"
    } else {
        Write-Host "Aucun raccourci de démarrage à supprimer."
    }
    return
}

if ([string]::IsNullOrWhiteSpace($ExePath)) {
    throw "Le paramètre -ExePath est obligatoire."
}
if (-not (Test-Path $ExePath)) {
    throw "Fichier introuvable : $ExePath"
}

$fullExePath = (Resolve-Path $ExePath).Path
$shell = New-Object -ComObject WScript.Shell
$shortcut = $shell.CreateShortcut($shortcutPath)
$shortcut.TargetPath = $fullExePath
$shortcut.WorkingDirectory = Split-Path $fullExePath -Parent
$shortcut.WindowStyle = 7
$shortcut.Save()
Write-Host "Raccourci de démarrage créé : $shortcutPath"

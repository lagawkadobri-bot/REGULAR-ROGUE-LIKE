[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

# --- SETTINGS ---
$GIT_NAME = "lagawkadobri-bot"
$GIT_EMAIL = "lagawkadobri@gmail.com"
$REPO_URL = "https://github.com"
# ----------------

git config user.name $GIT_NAME
git config user.email $GIT_EMAIL
git remote set-url origin $REPO_URL

$timestamp = Get-Date -Format "yyyy-MM-dd HH:mm:ss"
$commitMessage = "fix Ui + seting mods"

Write-Host "Adding files..." -ForegroundColor Cyan
git add -A

Write-Host "Creating commit: $commitMessage" -ForegroundColor Cyan
git commit -m $commitMessage

Write-Host "Pushing to GitHub..." -ForegroundColor Yellow
git push

if ($LASTEXITCODE -eq 0) {
    Write-Host "SUCCESSFULLY PUSHED TO GITHUB!" -ForegroundColor Green
} else {
    Write-Host "PUSH FAILED! Check your internet or git status." -ForegroundColor Red
}

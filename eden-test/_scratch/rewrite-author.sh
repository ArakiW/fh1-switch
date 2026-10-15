#!/bin/sh
# Rewrite authorship on every commit to the GitHub account identity.
# Safe here only because this repository has never been pushed.
set -e
NAME='ArakiW'
EMAIL='20691233+ArakiW@users.noreply.github.com'

git -C "E:/AI/FH1_SWITCH" filter-branch -f --env-filter '
export GIT_AUTHOR_NAME="'"$NAME"'"
export GIT_AUTHOR_EMAIL="'"$EMAIL"'"
export GIT_COMMITTER_NAME="'"$NAME"'"
export GIT_COMMITTER_EMAIL="'"$EMAIL"'"
' -- --all

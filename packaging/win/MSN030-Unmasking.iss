; MSN030 Unmasking — Windows インストーラー（Inno Setup 6）
; GitHub Actions から:  iscc /DMyAppVersion=<ver> packaging\win\MSN030-Unmasking.iss
; AppId は製品ごとに固定。更新で変えない
#define MyAppName "MSN030 Unmasking"
#define BaseName "MSN030-Unmasking"
#define Target "MSN030Unmasking"
#define AppGuid "{{6C890404-A3C0-4073-B713-03D2048EC31D}"
#define SupportURL "https://github.com/kazufumi01/MSN030Unmasking/issues"
#include "common.iss"

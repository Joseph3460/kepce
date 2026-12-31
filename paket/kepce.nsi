Unicode true
!include MUI2.nsh
!include FileFunc.nsh
; makensis -DKAYNAK=<paket klasörü> -DCIKTI=<exe> -DSURUM=0.1.0 paket/kepce.nsi
Name "Kepçe"
OutFile "${CIKTI}"
; Yönetici izni istemez; yalnızca bu kullanıcıya kurar.
RequestExecutionLevel user
InstallDir "$LOCALAPPDATA\Programs\Kepce"
SetCompressor /SOLID lzma
!define UYGULAMA "Software\Microsoft\Windows\CurrentVersion\Uninstall\Kepce"
!define MUI_ICON "${__FILEDIR__}\..\app\kepce.ico"
!define MUI_UNICON "${__FILEDIR__}\..\app\kepce.ico"
!define MUI_FINISHPAGE_RUN "$INSTDIR\bin\kepce.exe"
!define MUI_FINISHPAGE_RUN_TEXT "Kepçe'yi aç"
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "Turkish"

; Açık programın dosyası değiştirilemez; kullanıcı kendisi kapatsın ki indirmesi yarıda kalmasın.
!macro ACIKSA_BEKLE
  dene:
  IfFileExists "$INSTDIR\bin\kepce.exe" 0 kapali
  ClearErrors
  FileOpen $0 "$INSTDIR\bin\kepce.exe" a
  IfErrors 0 kapat
  MessageBox MB_RETRYCANCEL|MB_ICONEXCLAMATION "Kepçe açık. Saatin yanındaki simgesine sağ tıkla, Çık'ı seç, sonra Yeniden Dene'ye bas." /SD IDCANCEL IDRETRY dene
  SetErrorLevel 2
  Quit
  kapat:
  FileClose $0
  kapali:
!macroend

Section
  !insertmacro ACIKSA_BEKLE
  RMDir /r "$INSTDIR\bin"
  RMDir /r "$INSTDIR\lib"
  RMDir /r "$INSTDIR\share"
  SetOutPath "$INSTDIR"
  File /r "${KAYNAK}\*"
  WriteUninstaller "$INSTDIR\kaldir.exe"
  CreateShortcut "$SMPROGRAMS\Kepçe.lnk" "$INSTDIR\bin\kepce.exe"
  WriteRegStr HKCU "${UYGULAMA}" "DisplayName" "Kepçe"
  WriteRegStr HKCU "${UYGULAMA}" "DisplayVersion" "${SURUM}"
  WriteRegStr HKCU "${UYGULAMA}" "DisplayIcon" "$INSTDIR\bin\kepce.exe"
  WriteRegStr HKCU "${UYGULAMA}" "Publisher" "Joseph3460"
  WriteRegStr HKCU "${UYGULAMA}" "UninstallString" '"$INSTDIR\kaldir.exe"'
  WriteRegStr HKCU "${UYGULAMA}" "QuietUninstallString" '"$INSTDIR\kaldir.exe" /S'
  ${GetSize} "$INSTDIR" "/S=0K" $0 $1 $2
  WriteRegDWORD HKCU "${UYGULAMA}" "EstimatedSize" $0
SectionEnd

; İndirilen dosyalara, ayarlara ve geçmişe dokunmaz.
Section "Uninstall"
  !insertmacro ACIKSA_BEKLE
  RMDir /r "$INSTDIR\bin"
  RMDir /r "$INSTDIR\lib"
  RMDir /r "$INSTDIR\share"
  Delete "$INSTDIR\LICENSE"
  Delete "$INSTDIR\kaldir.exe"
  RMDir "$INSTDIR"
  Delete "$SMPROGRAMS\Kepçe.lnk"
  DeleteRegKey HKCU "${UYGULAMA}"
  !macro KOPRU_SIL TARAYICI
    DeleteRegKey HKCU "Software\${TARAYICI}\NativeMessagingHosts\io.github.joseph3460.kepce"
  !macroend
  !insertmacro KOPRU_SIL "Mozilla"
  !insertmacro KOPRU_SIL "Google\Chrome"
  !insertmacro KOPRU_SIL "Chromium"
  !insertmacro KOPRU_SIL "Microsoft\Edge"
  !insertmacro KOPRU_SIL "BraveSoftware\Brave-Browser"
  !insertmacro KOPRU_SIL "Vivaldi"
SectionEnd

!macro NSIS_HOOK_POSTINSTALL
  DetailPrint "Installing Microsoft GameInput Runtime..."
  ExecWait '"$SYSDIR\msiexec.exe" /i "$INSTDIR\dependencies\GameInputRedist.msi" /qn /norestart' $0

  ${If} $0 != 0
  ${AndIf} $0 != 1638
  ${AndIf} $0 != 1641
  ${AndIf} $0 != 3010
    MessageBox MB_ICONSTOP|MB_OK "Microsoft GameInput Runtime installation failed (error $0)."
    Abort
  ${EndIf}
!macroend

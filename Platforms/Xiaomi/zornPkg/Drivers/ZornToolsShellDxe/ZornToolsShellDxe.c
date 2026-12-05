/** @file
  A UniXNU Tools entry that starts the EDK II UEFI Shell out of this firmware
  volume.

  The shell is built into FvMain (ShellPkg/Application/Shell/Shell.inf), so no
  file system and no external media are needed: the driver reads the shell's
  PE32 section through EFI_FIRMWARE_VOLUME2_PROTOCOL and hands it to
  LoadImage. Console input/output are the platform's own (ConSplitter with the
  serial port, USB keyboard and buttons), so the shell behaves like a normal
  full-screen UEFI shell.

  Copyright (c) 2026, UniXNU contributors. All rights reserved.
  SPDX-License-Identifier: BSD-2-Clause-Patent
**/

#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/DebugLib.h>
#include <Library/MemoryAllocationLib.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Protocol/FirmwareVolume2.h>
#include <Protocol/GraphicsOutput.h>
#include <Protocol/UniXNUMenuPlugin.h>

STATIC EFI_HANDLE                  mDriverImage = NULL;
STATIC EFI_HANDLE                  mPluginHandle = NULL;
STATIC UNIXNU_MENU_PLUGIN_PROTOCOL  mPlugin;

/**
  Read the PE32 section of a firmware volume file.

  @param[in]  NameGuid  File name GUID inside the volume.
  @param[out] Buffer    Allocated PE image.
  @param[out] Size      Size of the image in bytes.
**/
STATIC
EFI_STATUS
ReadFvImage (
  IN  CONST EFI_GUID  *NameGuid,
  OUT VOID            **Buffer,
  OUT UINTN           *Size
  )
{
  EFI_STATUS                     Status;
  EFI_HANDLE                     *Handles;
  UINTN                          Count;
  UINTN                          Index;
  EFI_FIRMWARE_VOLUME2_PROTOCOL  *Fv;
  VOID                           *Key;
  EFI_FV_FILETYPE                FileType;
  EFI_GUID                       FileName;
  EFI_FV_FILE_ATTRIBUTES         Attributes;
  UINTN                          FileSize;
  UINT32                         AuthenticationStatus;

  Status = gBS->LocateHandleBuffer (
                  ByProtocol,
                  &gEfiFirmwareVolume2ProtocolGuid,
                  NULL,
                  &Count,
                  &Handles
                  );
  if (EFI_ERROR (Status)) {
    return Status;
  }

  Status = EFI_NOT_FOUND;
  for (Index = 0; Index < Count; Index++) {
    if (EFI_ERROR (gBS->HandleProtocol (Handles[Index], &gEfiFirmwareVolume2ProtocolGuid, (VOID **)&Fv))) {
      continue;
    }

    Key = NULL;
    while (!EFI_ERROR (Fv->GetNextFile (Fv, &Key, &FileType, &FileName, &Attributes, &FileSize))) {
      if (!CompareGuid (&FileName, NameGuid)) {
        continue;
      }

      Status = Fv->ReadSection (
                     Fv,
                     NameGuid,
                     EFI_SECTION_PE32,
                     0,
                     Buffer,
                     Size,
                     &AuthenticationStatus
                     );
      break;
    }

    if (!EFI_ERROR (Status)) {
      break;
    }
  }

  FreePool (Handles);
  return Status;
}

STATIC
VOID
EFIAPI
ShowMissingShell (
  IN CONST UNIXNU_MENU_PLUGIN_PROTOCOL  *This,
  IN UNIXNU_MENU_PLUGIN_DRAW_STATUS     DrawStatus
  )
{
  DrawStatus (This, 1, L"UEFI Shell is not in this firmware volume");
}

/**
  Tools entry: start the UEFI Shell and return to the Tools menu when it exits.
**/
STATIC
EFI_STATUS
EFIAPI
ShellRun (
  IN UNIXNU_MENU_PLUGIN_PROTOCOL     *This,
  IN EFI_GRAPHICS_OUTPUT_PROTOCOL    *Gop,
  IN CONST UNIXNU_PLUGIN_RECT        *Content,
  IN UNIXNU_MENU_PLUGIN_DRAW_STATUS   DrawStatus
  )
{
  EFI_STATUS  Status;
  VOID        *Image = NULL;
  UINTN       ImageSize;
  EFI_HANDLE  ShellImage;

  (VOID)Gop;
  (VOID)Content;

  Status = ReadFvImage (&gUefiShellFileGuid, &Image, &ImageSize);
  if (EFI_ERROR (Status) || (Image == NULL) || (ImageSize == 0)) {
    ShowMissingShell (This, DrawStatus);
    gBS->Stall (2000000);
    return EFI_NOT_FOUND;
  }

  //
  // The shell owns the screen while it runs. Cursor back on, screen cleared so
  // the menu does not show through the shell's first page.
  //
  if (gST->ConOut != NULL) {
    gST->ConOut->EnableCursor (gST->ConOut, TRUE);
    gST->ConOut->ClearScreen (gST->ConOut);
  }

  ShellImage = NULL;
  Status     = gBS->LoadImage (TRUE, mDriverImage, NULL, Image, ImageSize, &ShellImage);
  FreePool (Image);
  if (EFI_ERROR (Status)) {
    DrawStatus (This, 1, L"UEFI Shell could not be loaded");
    gBS->Stall (2000000);
    return Status;
  }

  Status = gBS->StartImage (ShellImage, NULL, NULL);
  gBS->UnloadImage (ShellImage);

  if (gST->ConOut != NULL) {
    gST->ConOut->EnableCursor (gST->ConOut, FALSE);
  }

  DrawStatus (This, 1, L"UEFI Shell exited");
  return EFI_SUCCESS;
}

EFI_STATUS
EFIAPI
ZornToolsShellEntry (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  EFI_STATUS  Status;

  mDriverImage = ImageHandle;

  mPlugin.Signature = UNIXNU_MENU_PLUGIN_PROTOCOL_SIGNATURE;
  mPlugin.Version   = UNIXNU_MENU_PLUGIN_PROTOCOL_VERSION;
  mPlugin.Title     = L"UEFI Shell";
  mPlugin.Run       = ShellRun;

  Status = gBS->InstallProtocolInterface (
                  &mPluginHandle,
                  &gUniXNUMenuPluginProtocolGuid,
                  EFI_NATIVE_INTERFACE,
                  &mPlugin
                  );
  if (EFI_ERROR (Status)) {
    DEBUG ((DEBUG_ERROR, "ZornToolsShell: install failed %r\n", Status));
  }

  return EFI_SUCCESS;
}

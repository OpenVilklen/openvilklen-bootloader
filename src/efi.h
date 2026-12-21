/*
 * efi.h - minimal UEFI definitions for OpenVilklen.
 * Only what the bootloader needs. Layouts follow UEFI spec 2.10.
 * Unused function slots are kept as plain pointers so offsets stay right.
 */
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdarg.h>

#define EFIAPI /* x86_64-unknown-windows already uses the Win64 (UEFI) ABI */

typedef uint8_t  UINT8;
typedef uint16_t UINT16;
typedef uint32_t UINT32;
typedef uint64_t UINT64;
typedef uint64_t UINTN;
typedef uint16_t CHAR16;
typedef uint8_t  BOOLEAN;
typedef void     VOID;
typedef UINTN    EFI_STATUS;
typedef void    *EFI_HANDLE;
typedef void    *EFI_EVENT;

#define EFI_ERR(n)           ((EFI_STATUS)(0x8000000000000000ULL | (n)))
#define EFI_SUCCESS          0
#define EFI_LOAD_ERROR       EFI_ERR(1)
#define EFI_INVALID_PARAMETER EFI_ERR(2)
#define EFI_UNSUPPORTED      EFI_ERR(3)
#define EFI_BAD_BUFFER_SIZE  EFI_ERR(4)
#define EFI_BUFFER_TOO_SMALL EFI_ERR(5)
#define EFI_NOT_READY        EFI_ERR(6)
#define EFI_DEVICE_ERROR     EFI_ERR(7)
#define EFI_OUT_OF_RESOURCES EFI_ERR(9)
#define EFI_NOT_FOUND        EFI_ERR(14)
#define EFI_ABORTED          EFI_ERR(21)
#define EFI_SECURITY_VIOLATION EFI_ERR(26)
#define EFI_ERROR(s)         ((int64_t)(s) < 0)

typedef struct { UINT32 d1; UINT16 d2, d3; UINT8 d4[8]; } EFI_GUID;

typedef struct { UINT64 Signature; UINT32 Revision, HeaderSize, CRC32, Reserved; } EFI_TABLE_HEADER;

/* ---- device path ---- */
typedef struct { UINT8 Type, SubType; UINT8 Length[2]; } EFI_DEVICE_PATH;
#define DP_END_TYPE    0x7f
#define DP_END_ENTIRE  0xff
#define DP_MEDIA_TYPE  0x04
#define DP_MEDIA_FILE  0x04
#define DP_MEDIA_VENDOR 0x03

/* ---- text I/O ---- */
typedef struct { UINT16 ScanCode; CHAR16 UnicodeChar; } EFI_INPUT_KEY;

struct SIMPLE_TEXT_INPUT;
typedef struct SIMPLE_TEXT_INPUT {
    EFI_STATUS (EFIAPI *Reset)(struct SIMPLE_TEXT_INPUT *, BOOLEAN);
    EFI_STATUS (EFIAPI *ReadKeyStroke)(struct SIMPLE_TEXT_INPUT *, EFI_INPUT_KEY *);
    EFI_EVENT WaitForKey;
} EFI_SIMPLE_TEXT_INPUT;

typedef struct { int32_t MaxMode, Mode, Attribute, CursorColumn, CursorRow; BOOLEAN CursorVisible; } EFI_TEXT_OUTPUT_MODE;

struct SIMPLE_TEXT_OUTPUT;
typedef struct SIMPLE_TEXT_OUTPUT {
    EFI_STATUS (EFIAPI *Reset)(struct SIMPLE_TEXT_OUTPUT *, BOOLEAN);
    EFI_STATUS (EFIAPI *OutputString)(struct SIMPLE_TEXT_OUTPUT *, CHAR16 *);
    EFI_STATUS (EFIAPI *TestString)(struct SIMPLE_TEXT_OUTPUT *, CHAR16 *);
    EFI_STATUS (EFIAPI *QueryMode)(struct SIMPLE_TEXT_OUTPUT *, UINTN, UINTN *, UINTN *);
    EFI_STATUS (EFIAPI *SetMode)(struct SIMPLE_TEXT_OUTPUT *, UINTN);
    EFI_STATUS (EFIAPI *SetAttribute)(struct SIMPLE_TEXT_OUTPUT *, UINTN);
    EFI_STATUS (EFIAPI *ClearScreen)(struct SIMPLE_TEXT_OUTPUT *);
    EFI_STATUS (EFIAPI *SetCursorPosition)(struct SIMPLE_TEXT_OUTPUT *, UINTN, UINTN);
    EFI_STATUS (EFIAPI *EnableCursor)(struct SIMPLE_TEXT_OUTPUT *, BOOLEAN);
    EFI_TEXT_OUTPUT_MODE *Mode;
} EFI_SIMPLE_TEXT_OUTPUT;

/* colours (foreground 0-15, background 0-7) */
#define CLR_BLACK 0
#define CLR_BLUE 1
#define CLR_GREEN 2
#define CLR_CYAN 3
#define CLR_RED 4
#define CLR_MAGENTA 5
#define CLR_BROWN 6
#define CLR_LGRAY 7
#define CLR_DGRAY 8
#define CLR_LBLUE 9
#define CLR_LGREEN 10
#define CLR_LCYAN 11
#define CLR_LRED 12
#define CLR_LMAGENTA 13
#define CLR_YELLOW 14
#define CLR_WHITE 15
#define ATTR(fg, bg) ((UINTN)((fg) | ((bg) << 4)))

/* scan codes */
#define SCAN_UP 0x01
#define SCAN_DOWN 0x02
#define SCAN_RIGHT 0x03
#define SCAN_LEFT 0x04
#define SCAN_HOME 0x05
#define SCAN_END 0x06
#define SCAN_DELETE 0x08
#define SCAN_PGUP 0x09
#define SCAN_PGDN 0x0A
#define SCAN_ESC 0x17

/* ---- file system ---- */
typedef struct { UINT16 Year; UINT8 Month, Day, Hour, Minute, Second, Pad1; UINT32 Nanosecond; int16_t TimeZone; UINT8 Daylight, Pad2; } EFI_TIME;

typedef struct {
    UINT64 Size, FileSize, PhysicalSize;
    EFI_TIME CreateTime, LastAccessTime, ModificationTime;
    UINT64 Attribute;
    CHAR16 FileName[1];
} EFI_FILE_INFO;
#define EFI_FILE_DIRECTORY 0x10ULL
#define EFI_FILE_MODE_READ 1ULL

struct EFI_FILE;
typedef struct EFI_FILE {
    UINT64 Revision;
    EFI_STATUS (EFIAPI *Open)(struct EFI_FILE *, struct EFI_FILE **, CHAR16 *, UINT64, UINT64);
    EFI_STATUS (EFIAPI *Close)(struct EFI_FILE *);
    void *Delete;
    EFI_STATUS (EFIAPI *Read)(struct EFI_FILE *, UINTN *, void *);
    void *Write, *GetPosition;
    EFI_STATUS (EFIAPI *SetPosition)(struct EFI_FILE *, UINT64);
    EFI_STATUS (EFIAPI *GetInfo)(struct EFI_FILE *, EFI_GUID *, UINTN *, void *);
    void *SetInfo, *Flush;
} EFI_FILE_PROTOCOL;

typedef struct EFI_SIMPLE_FS {
    UINT64 Revision;
    EFI_STATUS (EFIAPI *OpenVolume)(struct EFI_SIMPLE_FS *, EFI_FILE_PROTOCOL **);
} EFI_SIMPLE_FS;

/* ---- loaded image ---- */
typedef struct {
    UINT32 Revision;
    EFI_HANDLE ParentHandle;
    void *SystemTable;
    EFI_HANDLE DeviceHandle;
    EFI_DEVICE_PATH *FilePath;
    void *Reserved;
    UINT32 LoadOptionsSize;
    void *LoadOptions;
    void *ImageBase;
    UINT32 ImageCodeType, ImageDataType;
    void *Unload;
} EFI_LOADED_IMAGE;

/* ---- LoadFile2 (used to hand the initrd to the Linux EFI stub) ---- */
typedef struct EFI_LOAD_FILE2 {
    EFI_STATUS (EFIAPI *LoadFile)(struct EFI_LOAD_FILE2 *, EFI_DEVICE_PATH *, BOOLEAN, UINTN *, void *);
} EFI_LOAD_FILE2;

/* ---- boot services ---- */
#define EVT_TIMER 0x80000000u
#define TPL_APPLICATION 4
typedef enum { TimerCancel = 0, TimerPeriodic = 1, TimerRelative = 2 } EFI_TIMER_DELAY;
#define EfiLoaderData 2
#define ByProtocol 2

typedef struct {
    EFI_TABLE_HEADER Hdr;
    void *RaiseTPL, *RestoreTPL, *AllocatePages, *FreePages, *GetMemoryMap;
    EFI_STATUS (EFIAPI *AllocatePool)(UINT32, UINTN, void **);
    EFI_STATUS (EFIAPI *FreePool)(void *);
    EFI_STATUS (EFIAPI *CreateEvent)(UINT32, UINTN, void *, void *, EFI_EVENT *);
    EFI_STATUS (EFIAPI *SetTimer)(EFI_EVENT, UINT32, UINT64);
    EFI_STATUS (EFIAPI *WaitForEvent)(UINTN, EFI_EVENT *, UINTN *);
    void *SignalEvent;
    EFI_STATUS (EFIAPI *CloseEvent)(EFI_EVENT);
    void *CheckEvent;
    EFI_STATUS (EFIAPI *InstallProtocolInterface)(EFI_HANDLE *, EFI_GUID *, UINT32, void *);
    void *ReinstallProtocolInterface;
    EFI_STATUS (EFIAPI *UninstallProtocolInterface)(EFI_HANDLE, EFI_GUID *, void *);
    EFI_STATUS (EFIAPI *HandleProtocol)(EFI_HANDLE, EFI_GUID *, void **);
    void *Reserved, *RegisterProtocolNotify, *LocateHandle, *LocateDevicePath, *InstallConfigurationTable;
    EFI_STATUS (EFIAPI *LoadImage)(BOOLEAN, EFI_HANDLE, EFI_DEVICE_PATH *, void *, UINTN, EFI_HANDLE *);
    EFI_STATUS (EFIAPI *StartImage)(EFI_HANDLE, UINTN *, CHAR16 **);
    void *Exit;
    EFI_STATUS (EFIAPI *UnloadImage)(EFI_HANDLE);
    void *ExitBootServices, *GetNextMonotonicCount;
    EFI_STATUS (EFIAPI *Stall)(UINTN);
    EFI_STATUS (EFIAPI *SetWatchdogTimer)(UINTN, UINT64, UINTN, CHAR16 *);
    void *ConnectController, *DisconnectController, *OpenProtocol, *CloseProtocol, *OpenProtocolInformation, *ProtocolsPerHandle;
    EFI_STATUS (EFIAPI *LocateHandleBuffer)(UINT32, EFI_GUID *, void *, UINTN *, EFI_HANDLE **);
    EFI_STATUS (EFIAPI *LocateProtocol)(EFI_GUID *, void *, void **);
    void *InstallMultipleProtocolInterfaces, *UninstallMultipleProtocolInterfaces, *CalculateCrc32, *CopyMem, *SetMem, *CreateEventEx;
} EFI_BOOT_SERVICES;

/* ---- runtime services ---- */
#define EFI_RESET_COLD 0
#define EFI_RESET_SHUTDOWN 2
typedef struct {
    EFI_TABLE_HEADER Hdr;
    void *GetTime, *SetTime, *GetWakeupTime, *SetWakeupTime, *SetVirtualAddressMap, *ConvertPointer;
    EFI_STATUS (EFIAPI *GetVariable)(CHAR16 *, EFI_GUID *, UINT32 *, UINTN *, void *);
    void *GetNextVariableName;
    EFI_STATUS (EFIAPI *SetVariable)(CHAR16 *, EFI_GUID *, UINT32, UINTN, void *);
    void *GetNextHighMonotonicCount;
    void (EFIAPI *ResetSystem)(UINT32, EFI_STATUS, UINTN, void *);
} EFI_RUNTIME_SERVICES;

typedef struct {
    EFI_TABLE_HEADER Hdr;
    CHAR16 *FirmwareVendor;
    UINT32 FirmwareRevision;
    EFI_HANDLE ConsoleInHandle;
    EFI_SIMPLE_TEXT_INPUT *ConIn;
    EFI_HANDLE ConsoleOutHandle;
    EFI_SIMPLE_TEXT_OUTPUT *ConOut;
    EFI_HANDLE StandardErrorHandle;
    EFI_SIMPLE_TEXT_OUTPUT *StdErr;
    EFI_RUNTIME_SERVICES *RuntimeServices;
    EFI_BOOT_SERVICES *BootServices;
    UINTN NumberOfTableEntries;
    void *ConfigurationTable;
} EFI_SYSTEM_TABLE;

/* ---- GUIDs (defined in util.c) ---- */
extern EFI_GUID gLoadedImageGuid, gSimpleFsGuid, gDevicePathGuid, gLoadFile2Guid,
                gLinuxInitrdMediaGuid, gFileInfoGuid, gGlobalVariableGuid;

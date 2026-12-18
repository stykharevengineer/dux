#pragma once

namespace dux::gui {

enum class Lang { En, Ru };

void set_lang(Lang lang);
Lang lang();

// Every user-visible string of the app.
enum class S {
    Tagline, PathHint, Browse, Scan, QuickStart, Volumes, Recent, Clear, DropHint, FreeOf,
    Home, Desktop, Documents, Downloads, Pictures, Music, Videos,
    Scanning, Files, Folders, Size, Speed, PerSec, Cancel, Elapsed,
    TabContents, TabLargest, TabTypes,
    ColName, ColSize, ColShare, ColFiles, ColLocation, ColType, ColCount,
    UpOneLevel, SmallerFiles, NoExt, Items,
    ColorBy, ColorFolders, ColorTypes, Depth,
    TipUp, TipRescan, TipNewScan, TipSettings,
    MenuOpen, MenuReveal, MenuCopy, MenuScanHere,
    StatusFiles, StatusFolders, StatusIn, Unreadable, Disk,
    Theme, Language, SizeMode, SizeDisk, SizeApparent, About, AboutLine, License, BuiltWith, Close,
    ToastCancelled, ToastCopied, ToastNotFound, ToastFailed,
    PickerTitle, Places, ScanThis, NoSubfolders, CannotOpen, Up,
    ThemeNebula, ThemeDaylight, ThemePhosphor,
    CatImage, CatVideo, CatAudio, CatArchive, CatDocument, CatCode, CatBinary, CatOther,
    EmptyFolder, OfTotal,
    HiddenSpace, HiddenSpaceTip, FullDiskAccessHint, OpenPrivacySettings, UnreadableTip, UnreadableTipMac,
};

const char* tr(S s);

}  // namespace dux::gui

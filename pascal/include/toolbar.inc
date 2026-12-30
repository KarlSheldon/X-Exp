{ AmigaOS68k Clean-Room Toolbar & Window-Attached Menu Constants (toolbar.library v47) }
const
  TOOLBARNAME     = 'toolbar.library';
  TOOLBAR_VERSION = 47;

  { Dock edges (0..3 toolbars, 4 window-attached menu bar) }
  TB_DOCK_TOP     = 0;
  TB_DOCK_BOTTOM  = 1;
  TB_DOCK_LEFT    = 2;
  TB_DOCK_RIGHT   = 3;
  TB_DOCK_MENUBAR = 4;

  { Tile flags }
  TBF_SEPARATOR   = $0001;
  TBF_DISABLED    = $0002;
  TBF_TOGGLE      = $0004;
  TBF_CHECKED     = $0008;
  TBF_SHOWLABEL   = $0010;

  { Graphic types }
  TBG_NONE        = 0;
  TBG_ARGB32      = 1;
  TBG_IMAGE       = 2;
  TBG_BUILTIN     = 3;

  { Built-in GlowIcon glyph IDs }
  TBI_NEW         = 1;
  TBI_OPEN        = 2;
  TBI_SAVE        = 3;
  TBI_PRINT       = 4;
  TBI_CUT         = 5;
  TBI_COPY        = 6;
  TBI_PASTE       = 7;
  TBI_UNDO        = 8;
  TBI_REDO        = 9;
  TBI_SEARCH      = 10;
  TBI_ZOOMIN      = 11;
  TBI_ZOOMOUT     = 12;
  TBI_INFO        = 13;
  TBI_PREFS       = 14;
  TBI_RUN         = 15;
  TBI_STOP        = 16;
  TBI_LEFT        = 17;
  TBI_RIGHT       = 18;
  TBI_UP          = 19;
  TBI_DOWN        = 20;
  TBI_HOME        = 21;
  TBI_HELP        = 22;
  TBI_CLOSE       = 23;
  TBI_FOLDER      = 24;

  { Strip / Tile Tag IDs }
  TBA_DockEdge    = $8007B101;
  TBA_TileWidth   = $8007B102;
  TBA_TileHeight  = $8007B103;
  TBA_Padding     = $8007B104;
  TBA_Spacing     = $8007B105;
  TBA_Flags       = $8007B106;
  TBA_BgColor     = $8007B107;

  TBT_ID          = $8007B201;
  TBT_MenuCode    = $8007B202;
  TBT_Flags       = $8007B203;
  TBT_GfxType     = $8007B204;
  TBT_GfxData     = $8007B205;
  TBT_GfxWidth    = $8007B206;
  TBT_GfxHeight   = $8007B207;
  TBT_Label       = $8007B208;
  TBT_Tooltip     = $8007B209;
  TBT_AccentColor = $8007B20A;
  TBT_Disabled    = $8007B20B;
  TBT_Checked     = $8007B20C;

  { Menu helpers }
  MENUNULL        = $FFFF;
  NOITEM          = $3F;
  NOSUB           = $1F;

  { Window-attached menu / toolbar events }
  WB_EV_MENUPICK  = 8;
  WB_EV_TOOLBAR   = 9;
  WB_WIN_MENU     = $0004;

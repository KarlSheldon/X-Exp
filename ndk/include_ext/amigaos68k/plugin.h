#ifndef AMIGAOS68K_PLUGIN_H
#define AMIGAOS68K_PLUGIN_H

/* AMPL OS User-Facing Plugin Descriptor (stored in SYS:Plugins/*.plugin).
 * Format (UTF-8 / ASCII text lines):
 *   AMPL
 *   NAME=<PluginName>
 *   VERSION=<Major.Minor>
 *   KIND=DOS|DATATYPE|AREXX
 *   CMD=<CommandName>
 *   EXEC=<AmigaDOS or ARexx command line>
 */
#define AMPL_KIND_DOS      "DOS"
#define AMPL_KIND_DATATYPE "DATATYPE"
#define AMPL_KIND_AREXX    "AREXX"

#endif /* AMIGAOS68K_PLUGIN_H */

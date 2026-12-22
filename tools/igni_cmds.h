/*
 * tools/igni_cmds.h — Unified Pure-C11 `igni` CLI Subcommand Entrypoints
 *
 * Single executable (`bin/igni`, plus static zero-dependency `bin/musl/igni`)
 * consolidating all 10 Ignite UI developer, verification & agent-native tools.
 */
#ifndef IGNI_CMDS_H
#define IGNI_CMDS_H

#include "../include/igniteui/core/iui_version.h"

#define IGNI_VERSION IGNITE_UI_VERSION_STRING

int igni_cmd_init(int argc, char **argv);
int igni_cmd_lint(int argc, char **argv);
int igni_cmd_verify(int argc, char **argv);
int igni_cmd_audit(int argc, char **argv);
int igni_cmd_ctl(int argc, char **argv);
int igni_cmd_workbench(int argc, char **argv);
int igni_cmd_doc(int argc, char **argv);
int igni_cmd_schema(int argc, char **argv);
int igni_cmd_doctor(int argc, char **argv);
int igni_cmd_learn(int argc, char **argv);

#endif /* IGNI_CMDS_H */

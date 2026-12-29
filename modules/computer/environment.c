/*
 *    HardInfo - Displays System Information
 *    Copyright (C) 2003-2008 L. A. F. Pereira <l@tia.mat.br>
 *
 *    This program is free software; you can redistribute it and/or modify
 *    it under the terms of the GNU General Public License as published by
 *    the Free Software Foundation, version 2 or later.
 *
 *    This program is distributed in the hope that it will be useful,
 *    but WITHOUT ANY WARRANTY; without even the implied warranty of
 *    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *    GNU General Public License for more details.
 *
 *    You should have received a copy of the GNU General Public License
 *    along with this program; if not, write to the Free Software
 *    Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301 USA
 */

#include "hardinfo.h"
#include "computer.h"

gint comparEnv (gpointer a, gpointer b) {return strcmp( (char*)a, (char*)b );}

static gchar *_env = NULL;
void scan_env_var(gboolean reload)
{
    SCAN_START();

    gchar **envlist;
    gchar *st;
    gint i;
    GList *list=NULL, *a;

    g_free(_env);
    _env = NULL;

    /* Sort by variable name before adding the numeric row tags. */
    for (i = 0, envlist = g_listenv(); envlist[i]; i++)
        list = g_list_prepend(list, envlist[i]);
    list=g_list_sort(list,(GCompareFunc)comparEnv);

    for (i = 0, a = list; a; a = a->next, i++) {
        const gchar *name = a->data;
        st=strwrap(g_strdup(g_getenv(name)),80,':');
	//remove curly braces
	st=strreplace(st,"{","");
	st=strreplace(st,"}","");
        _env = h_strdup_cprintf("$%d$%s=%s\n", _env, i, name, st);
        g_free(st);
    }
    g_list_free(list);
    g_strfreev(envlist);

    SCAN_END();
}

gchar *callback_env_var(void)
{
    struct Info *info = info_new();

    info_add_computed_group(info, _("Environment Variables"), _env);
    info_set_column_title(info, "TextValue", _("Variable"));
    info_set_column_title(info, "Value", _("Value"));
    info_set_column_headers_visible(info, TRUE);
    //info_set_view_type(info, SHELL_VIEW_DUAL);

    return info_flatten(info);
}

/*
 *    HardInfo - Displays System Information
 *    Copyright (C) 2003-2006 L. A. F. Pereira <l@tia.mat.br>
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

#include <string.h>

#include "devices.h"
#include "expr.h"
#include "hardinfo.h"
#include "socket.h"
#include "udisks2_util.h"
#include <stdlib.h>

#if defined(HAS_LIBSENSORS) && HAS_LIBSENSORS
#include <sensors/sensors.h>
#endif

gchar *sensors = NULL;
gchar *sensor_icons = NULL;
GHashTable *sensor_compute = NULL;
GHashTable *sensor_labels = NULL;
gboolean hwmon_first_run = TRUE;

static gchar *last_group = NULL;

static void read_sensor_labels(gchar *devname) {
    FILE *conf;
    gchar buf[256], *line, *p;
    gboolean lock = FALSE;
    gint i;

    /* Try to open lm-sensors config file sensors3.conf */
    conf = fopen("/etc/sensors3.conf", "r");

    /* If it fails, try to open sensors.conf */
    if (!conf)
        conf = fopen("/etc/sensors.conf", "r");

    if (!conf) {
        /* Cannot open config file. */
        return;
    }

    while (fgets(buf, 256, conf)) {
        line = buf;

        remove_linefeed(line);
        strend(line, '#');

        if (*line == '\0') {
            continue;
        } else if (lock && strstr(line, "label")) { /* label lines */
            gchar **names = g_strsplit(strstr(line, "label") + 5, " ", 0);
            gchar *key = NULL, *value = NULL;

            for (i = 0; names[i]; i++) {
                if (names[i][0] == '\0')
                    continue;

                if (!key)
                    key = g_strdup_printf("%s/%s", devname, names[i]);
                else if (!value)
                    value = g_strdup(names[i]);
                else {
                    gchar *old = value;
                    value = g_strconcat(old, " ", names[i], NULL);
                    g_free(old);
                }
            }

            if (key && value) {
                remove_quotes(value);
                g_hash_table_insert(sensor_labels, key, g_strstrip(value));
            } else {
                g_free(key);
                g_free(value);
            }

            g_strfreev(names);
        } else if (lock && strstr(line, "ignore")) { /* ignore lines */
            p = strstr(line, "ignore") + 6;
            if (!strchr(p, ' '))
                continue;

            while (*p == ' ')
                p++;
            if (*p == '\0')
                continue;
            g_hash_table_insert(sensor_labels, g_strdup_printf("%s/%s", devname, p), g_strdup("ignore"));
        } else if (lock && strstr(line, "compute")) { /* compute lines */
            strend(line, ',');
            gchar **formulas = g_strsplit(strstr(line, "compute") + 7, " ", 0);
            gchar *key = NULL, *formula = NULL;

            for (i = 0; formulas[i]; i++) {
                if (formulas[i][0] == '\0')
                    continue;

                if (!key)
                    key = g_strdup_printf("%s/%s", devname, formulas[i]);
                else if (!formula)
                    formula = g_strdup(formulas[i]);
                else {
                    gchar *old = formula;
                    formula = g_strconcat(old, formulas[i], NULL);
                    g_free(old);
                }
            }

            g_strfreev(formulas);
            if (key && formula) {
                GSList *postfix = math_string_to_postfix(formula);
                if (postfix)
                    g_hash_table_insert(sensor_compute, key, postfix);
                else
                    g_free(key);
            } else {
                g_free(key);
            }
            g_free(formula);
        } else if (g_str_has_prefix(line,
                                    "chip")) { /* chip lines (delimiter) */
            if (lock == FALSE) {
                gchar **chips = g_strsplit(line, " ", 0);

                for (i = 1; chips[i]; i++) {
                    strend(chips[i], '*');

                    if (chips[i][0] && g_str_has_prefix(chips[i] + 1, devname)) {
                        lock = TRUE;
                        break;
                    }
                }

                g_strfreev(chips);
            } else {
                break;
            }
        }
    }

    fclose(conf);
}

static int keynumber=0;
static void add_sensor(const char *type, const char *sensor, const char *parent,
                       double value, const char *unit, const char *icon)
{
    char key[64];

    snprintf(key, sizeof(key), "%s%d/%s", parent, keynumber++, sensor);

    if (SENSORS_GROUP_BY_TYPE) {
        // group by type
        if (g_strcmp0(last_group, type) != 0) {
            sensors = h_strdup_cprintf("[%s]\n", sensors, type);
            g_free(last_group);
            last_group = g_strdup(type);
        }
        sensors = h_strdup_cprintf("$%s$%s=%.2f%s|%s\n", sensors,
            key, sensor, value, unit, parent);
    } else {
        // group by device source / driver
        if (g_strcmp0(last_group, parent) != 0) {
            sensors = h_strdup_cprintf("[%s]\n", sensors, parent);
            g_free(last_group);
            last_group = g_strdup(parent);
        }
        sensors = h_strdup_cprintf("$%s$%s=%.2f%s|%s\n", sensors,
            key, sensor, value, unit, type);
    }

    if (icon != NULL) {
      sensor_icons = h_strdup_cprintf("Icon$%s$%s=%s.svg\n", sensor_icons, key, sensor, icon);
    }

    moreinfo_add_with_prefix("DEV", key, g_strdup_printf("%.2f%s", value, unit));

    lginterval = h_strdup_cprintf("UpdateInterval$%s=1000\n", lginterval, key);
}

static gchar *get_sensor_label_from_conf(gchar *key) {
    gchar *ret;
    ret = g_hash_table_lookup(sensor_labels, key);

    if (ret)
        return g_strdup(ret);

    return NULL;
}

static void sensor_compute_value_free(gpointer value) {
    if (value)
        math_postfix_free((GSList *)value, TRUE);
}

static float adjust_sensor(gchar *key, float value) {
    GSList *postfix;

    postfix = g_hash_table_lookup(sensor_compute, key);
    if (!postfix)
        return value;

    return math_postfix_eval(postfix, value);
}

static char *get_sensor_path(int number, const char *prefix) {
    return g_strdup_printf("/sys/class/hwmon/hwmon%d/%s", number, prefix);
}

static char *determine_devname_for_hwmon_path(char *path) {
    char *tmp, *devname = NULL;

    // device name
    tmp = g_strdup_printf("%s/name", path);
    g_file_get_contents(tmp, &devname, NULL, NULL);
    g_free(tmp);
    if(devname && strstr(devname,"w1_slave_temp")){//1 wire support
        g_free(devname);devname=NULL;
        tmp = g_strdup_printf("%s/device/name", path);
        g_file_get_contents(tmp, &devname, NULL, NULL);
        g_free(tmp);
	tmp=devname;
	devname = g_strdup_printf("1W:%s",devname);
	g_free(tmp);
    }
    if (devname)
        return g_strstrip(devname);

    // fallback: driver name (from driver link)
    tmp = g_strdup_printf("%s/device/driver", path);
    devname = g_file_read_link(tmp, NULL);
    g_free(tmp);

    if (!devname) {
        // fallback: device folder name (from device link)
        tmp = g_strdup_printf("%s/device", path);
        devname = g_file_read_link(tmp, NULL);
        g_free(tmp);
    }

    if (devname) {
        tmp = g_path_get_basename(devname);
        g_free(devname);
        return tmp;
    }

    return g_strdup("unknown");
}

struct HwmonSensor {
    const char *friendly_name;
    const char *value_file_regex;
    const char *value_path_format;
    const char *label_path_format;
    const char *key_format;
    const char *unit;
    const float adjust_ratio;
    const char *icon;
};

static const struct HwmonSensor hwmon_sensors[] = {
    {
        "Fan Speed",
        "^fan([0-9]+)_input$",
        "%s/fan%d_input",
        "%s/fan%d_label",
        "fan%d",
        " RPM",
        1.0,
        "fan"
    },
    {
        "Temperature",
        "^temp([0-9]+)_input$",
        "%s/temp%d_input",
        "%s/temp%d_label",
        "temp%d",
        "\302\260C",
        1000.0,
        "therm"
    },
    {
        "Voltage",
        "^in([0-9]+)_input$",
        "%s/in%d_input",
        "%s/in%d_label",
        "in%d",
        "V",
        1000.0,
        "bolt"
    },
    {
        "Current",
        "^curr([0-9]+)_input$",
        "%s/curr%d_input",
        "%s/curr%d_label",
        "curr%d",
        " A",
        1000.0,
        "bolt"
    },
    {
        "Power",
        "^power([0-9]+)_input$",
        "%s/power%d_input",
        "%s/power%d_label",
        "power%d",
        " W",
        1000000.0,
        "bolt"
    },
    {
        "CPU Voltage",
        "^cpu([0-9]+)_vid$",
        "%s/cpu%d_vid",
        NULL,
        "cpu%d_vid",
        " V",
        1000.0,
        "bolt"
    },
    {   NULL,NULL,NULL,NULL,NULL,NULL,0,NULL }
};

static const char *hwmon_prefix[] = {"device", "", NULL};

static gboolean read_raw_hwmon_value(gchar *path_hwmon, const gchar *item_path_format, int item_id, gchar **result){
    gchar *full_path;
    gboolean file_result;

    if (item_path_format == NULL)
        return FALSE;

    full_path = g_strdup_printf(item_path_format, path_hwmon, item_id);
    file_result = g_file_get_contents(full_path, result, NULL, NULL);

    g_free(full_path);

    return file_result;
}

static void read_sensors_hwmon(void) {
    int hwmon, count, min, max;
    gchar *path_hwmon, *tmp, *devname, *name, *mon, *key;
    const char **prefix, *entry;
    GDir *dir;
    GRegex *regex;
    GMatchInfo *match_info;
    GError *err = NULL;

    for (prefix = hwmon_prefix; *prefix; prefix++) {
        hwmon = 0;
        path_hwmon = get_sensor_path(hwmon, *prefix);
        while (path_hwmon && g_file_test(path_hwmon, G_FILE_TEST_EXISTS)) {
            const struct HwmonSensor *sensor;

            devname = determine_devname_for_hwmon_path(path_hwmon);
            DEBUG("hwmon%d has device=%s", hwmon, devname);
            if (hwmon_first_run) {
                read_sensor_labels(devname);
            }

            dir = g_dir_open(path_hwmon, 0, NULL);
            if (!dir) {
                g_free(path_hwmon);
                g_free(devname);
                path_hwmon = get_sensor_path(++hwmon, *prefix);
                continue;
            }

            for (sensor = hwmon_sensors; sensor->friendly_name; sensor++) {
                DEBUG("current sensor type=%s", sensor->friendly_name);
                regex = g_regex_new (sensor->value_file_regex, 0, 0, &err);
                if (err != NULL){
                    g_free(err);
                    err = NULL;
                    continue;
                }

                g_dir_rewind(dir);
                min = 999;
                max = -1;

                while ((entry = g_dir_read_name(dir))) {
                    g_regex_match(regex, entry, 0, &match_info);
                    if (g_match_info_matches(match_info)) {
                       tmp = g_match_info_fetch(match_info, 1);
                       count = atoi(tmp);
                       g_free (tmp);

                       if (count < min){
                           min = count;
                       }
                       if (count > max){
                           max = count;
                       }
                    }
                    g_match_info_free(match_info);
                }
                g_regex_unref(regex);

                for (count = min; count <= max; count++) {
		    if (!hwmon_first_run && strstr(devname,"1W:")) {continue;}//1W are slow - only read at first run

                    if (!read_raw_hwmon_value(path_hwmon, sensor->value_path_format, count, &tmp)) {
                        continue;
                    }

                    mon = g_strdup_printf(sensor->key_format, count);
                    key = g_strdup_printf("%s/%s", devname, mon);
                    name = get_sensor_label_from_conf(key);
                    if (name == NULL){
                        if (read_raw_hwmon_value(path_hwmon, sensor->label_path_format, count, &name)){
                            name = g_strchomp(name);
                        }
                        else{
                            name = g_strdup(mon);
                        }
                    }

                    if (!g_str_equal(name, "ignore")) {
                        float adjusted = adjust_sensor(key,
                            atof(tmp) / sensor->adjust_ratio);

                        add_sensor(sensor->friendly_name,
                                   name,
                                   devname,
                                   adjusted,
                                   sensor->unit,
                                   sensor->icon);
                    }

                    g_free(tmp);
                    g_free(mon);
                    g_free(key);
                    g_free(name);
                }
            }

            g_dir_close(dir);
            g_free(path_hwmon);
            g_free(devname);

            path_hwmon = get_sensor_path(++hwmon, *prefix);
        }
        g_free(path_hwmon);
    }
    hwmon_first_run = FALSE;
}

static void read_sensors_acpi(void) {
    const gchar *path_tz = "/proc/acpi/thermal_zone";

    if (g_file_test(path_tz, G_FILE_TEST_EXISTS)) {
        GDir *tz;

        if ((tz = g_dir_open(path_tz, 0, NULL))) {
            const gchar *entry;

            while ((entry = g_dir_read_name(tz))) {
                gchar *path =
                    g_strdup_printf("%s/%s/temperature", path_tz, entry);
                gchar *contents;

                if (g_file_get_contents(path, &contents, NULL, NULL)) {
                    int temperature;

                    sscanf(contents, "temperature: %d C", &temperature);

                    add_sensor("Temperature",
                               entry,
                               "ACPI Thermal Zone",
                               temperature,
                               "\302\260C",
                               "therm");
                }
            }

            g_dir_close(tz);
        }
    }
}

// Sensors for Apple PowerPC devices using Windfarm driver.
struct WindfarmSensorType {
    const char *type;
    const char *icon;
    const char *file_regex;
    const char *unit;
    gboolean    with_decimal_p;
};
static const struct WindfarmSensorType windfarm_sensor_types[] = {
    {"Fan Speed", "fan", "^[a-z-]+-fan(-[0-9]+)?$", " RPM", FALSE},
    {"Temperature", "therm", "^[a-z-]+-temp(-[0-9]+)?$", "\302\260C", TRUE},
    {"Power", "bolt", "^[a-z-]+-power(-[0-9]+)?$", " W", TRUE},
    {"Current", "bolt", "^[a-z-]+-current(-[0-9]+)?$", " A", TRUE},
    {"Voltage", "bolt", "^[a-z-]+-voltage(-[0-9]+)?$", " V", TRUE},
    { }
};
static void read_sensors_windfarm(void)
{
    const gchar *path_wf = "/sys/devices/platform/windfarm.0";
    GDir *wf;
    gchar *tmp = NULL;
    gint v1, v2;
    double value;

    wf = g_dir_open(path_wf, 0, NULL);
    if (wf) {
        GRegex *regex;
        GError *err = NULL;
        const gchar *entry;
        const struct WindfarmSensorType *sensor;

        for (sensor = windfarm_sensor_types; sensor->type; sensor++) {
            DEBUG("current windfarm sensor type=%s", sensor->type);
            regex = g_regex_new(sensor->file_regex, 0, 0, &err);
            if (err != NULL) {
                g_free(err);
                err = NULL;
                continue;
            }

            g_dir_rewind(wf);

            while ((entry = g_dir_read_name(wf))) {
                if (g_regex_match(regex, entry, 0, NULL)) {
                    gchar *path = g_strdup_printf("%s/%s", path_wf, entry);
                    if (g_file_get_contents(path, &tmp, NULL, NULL)) {

                        if (sensor->with_decimal_p) {
                            // format source
                            // https://elixir.free-electrons.com/linux/v5.14/source/drivers/macintosh/windfarm_core.c#L301
                            sscanf(tmp, "%d.%03d", &v1, &v2);
                            value = v1 + (v2 / 1000.0);
                        } else {
                            value = (double)atoi(tmp);
                        }
                        g_free(tmp);

                        tmp = g_strdup(entry);
                        add_sensor(sensor->type, g_strdelimit(tmp, "-", ' '),
                                   "windfarm", value, sensor->unit,
                                   sensor->icon);
                        g_free(tmp);
                    }
                    g_free(path);
                }
            }
            g_regex_unref(regex);
        }
        g_dir_close(wf);
    }
}

static void read_sensors_sys_thermal(void) {
    const gchar *path_tz = "/sys/class/thermal";

    if (g_file_test(path_tz, G_FILE_TEST_EXISTS)) {
        GDir *tz;

        if ((tz = g_dir_open(path_tz, 0, NULL))) {
            const gchar *entry;

            while ((entry = g_dir_read_name(tz))) {
                gchar *path = g_strdup_printf("%s/%s/temp", path_tz, entry);
                gchar *contents;

                if (g_file_get_contents(path, &contents, NULL, NULL)) {
                    int temperature;

                    sscanf(contents, "%d", &temperature);

                    add_sensor("Temperature",
                               entry,
                               "thermal",
                               temperature / 1000.0,
                               "\302\260C",
                               "therm");

                    g_free(contents);
                }
            }

            g_dir_close(tz);
        }
    }
}


static void read_sensors_cpufreq(void) {
    const gchar *path = "/proc/cpuinfo";
    gchar *contents, *cpupath;
    int cpuid = 0, added = 0;

    cpupath = g_strdup_printf("/sys/devices/system/cpu/cpu%d/cpufreq/scaling_cur_freq", cpuid);
    while (g_file_get_contents(cpupath, &contents, NULL, NULL)) {
        int freq;
        if (contents && (sscanf(contents, "%d", &freq) == 1)) {
            gchar *cpuid_str = g_strdup_printf("cpu%d", cpuid);

            add_sensor("CPU Frequency", cpuid_str, "cpufreq", (float)freq / 1000, " MHz", "processor");

            added++;
            g_free(cpuid_str);
        }
        g_free(contents);
        g_free(cpupath);
        cpuid++;
        cpupath = g_strdup_printf("/sys/devices/system/cpu/cpu%d/cpufreq/scaling_cur_freq", cpuid);
    }
    g_free(cpupath);

    if (!added && g_file_get_contents(path, &contents, NULL, NULL)) {
        gchar *p = contents;

        cpuid = 0;
        while ((p = strstr(p, "cpu MHz")) != NULL) {
            gchar *eol = strchr(p, '\n');
            gchar *colon = strchr(p, ':');
            if (colon && (!eol || colon < eol)) {
                gchar *end = NULL;
                gdouble freq = g_ascii_strtod(colon + 1, &end);

                if (end != colon + 1) {
                    gchar *cpuid_str = g_strdup_printf("cpu%d", cpuid);

                    add_sensor("CPU Frequency", cpuid_str, "core", (float)freq, " MHz", "processor");
                    cpuid++;
                    g_free(cpuid_str);
                }
            }
            p += 7;
        }
        g_free(contents);
    }
}

static void read_sensors_omnibook(void) {
    const gchar *path_ob = "/proc/omnibook/temperature";
    gchar *contents;

    if (g_file_get_contents(path_ob, &contents, NULL, NULL)) {
        int temperature;

        sscanf(contents, "CPU temperature: %d C", &temperature);

        add_sensor("Temperature",
                   "CPU",
                   "omnibook",
                   temperature,
                   "\302\260C",
                   "therm");

        g_free(contents);
    }
}

gchar *add_ipmi_sensors(gchar *line){
    if(!line || strlen(line)<10 || strstr(line,"ID")) return NULL;

    gchar **v=g_strsplit(line," | ", -1);
    if(!v || g_strv_length(v)<5) {
        g_strfreev(v);
        return NULL;
    }
    gchar *label=g_strstrip(v[1]);
    gchar *unit=g_strstrip(v[4]);
    if(*label == '\0' || *unit == '\0') {
        g_strfreev(v);
        return NULL;
    }
    float f=(float)g_ascii_strtod(v[3], NULL);
    if(strstr(unit,"C"))   {add_sensor("Temperature", label, "ipmi", f, "\302\260C", "therm");}
    if(strstr(unit,"RPM")) {add_sensor("Fan Speed", label, "ipmi", f, " RPM", "fan");}
    if(strstr(unit,"A"))   {add_sensor("Current", label, "ipmi", f, " A", "bolt");}
    if(strstr(unit,"V"))   {add_sensor("Voltage", label, "ipmi", f, " V", "bolt");}
    if(strstr(unit,"W"))   {add_sensor("Power", label, "ipmi", f, " W", "bolt");}
    g_strfreev(v);
    return NULL;
}
static void read_sensors_ipmi(void) {
    gchar *out=NULL,*err=NULL;

    //find_program("ipmi-sensors")
    //const gchar *cmd_line="sh -c 'ipmi-sensors --ignore-not-available-sensors|grep -v Presence|grep -v N/A'";
    //gboolean spawned = g_spawn_command_line_sync(cmd_line, &out, &err, NULL, NULL);
    gboolean spawned=g_file_get_contents("/run/hardinfo2/ipmi_sensors", &out, NULL, NULL);

    if (spawned && out) {
        fixline(out, add_ipmi_sensors);
    }
    g_free(out);
    g_free(err);
}

static void read_sensors_vram(void) {
    const gchar *path_drm = "/sys/class/drm";
    GDir *drm;

    if (!g_file_test(path_drm, G_FILE_TEST_IS_DIR))
        return;

    if ((drm = g_dir_open(path_drm, 0, NULL))) {
        const gchar *entry;
	double sum_used=0,sum_total=0;
	gint cnt=0;

        while ((entry = g_dir_read_name(drm))) {
            if (!g_str_has_prefix(entry, "card"))
                continue;

            gchar *used_path =
                g_strdup_printf("%s/%s/device/mem_info_vram_used",
                                path_drm, entry);
            gchar *total_path =
                g_strdup_printf("%s/%s/device/mem_info_vram_total",
                                path_drm, entry);
            gchar *contents = NULL;

            if (g_file_get_contents(used_path, &contents, NULL, NULL)) {
                guint64 used = g_ascii_strtoull(contents, NULL, 10);
		g_free(contents);
		if (g_file_get_contents(total_path, &contents, NULL, NULL)) {
		    guint64 total = g_ascii_strtoull(contents, NULL, 10);
		    g_free(contents);
		    if (total > 0) {
		        gchar *name = g_strdup_printf("vram_used_%s",entry);
			add_sensor("VRAM", name, "drm",
				   (double)used / 1073741824.0, " GB", "memory");
			g_free(name);
			name = g_strdup_printf("vram_free_%s",entry);
			add_sensor("VRAM", name, "drm",
				   (double)(total-used) / 1073741824.0, " GB", "memory");
			cnt++;
			sum_used+=used;
			sum_total+=total;
			g_free(name);
		    }
		}
            }
            g_free(used_path);
        }

        g_dir_close(drm);
	//total
	if(cnt>1) {
	    gchar *name = g_strdup_printf("vram_used_total");
	    add_sensor("VRAM", name, "drm",
		       (double)sum_used / 1073741824.0, " GB", "memory");
	    g_free(name);
	    name = g_strdup_printf("vram_free_total");
	    add_sensor("VRAM", name, "drm",
		       (double)(sum_total-sum_used) / 1073741824.0, " GB", "memory");
	    g_free(name);
	}
    }
}

static void read_sensors_udisks2(void) {
    GSList *node;
    GSList *temps;
    udiskt *disk;

    temps = get_udisks2_temps();
    if (temps == NULL)
        return;

    for (node = temps; node != NULL; node = node->next) {
        disk = (udiskt *)node->data;
        add_sensor("Drive Temperature",
                   disk->drive,
                   "udisks2",
                   disk->temperature,
                   "\302\260C",
                   "therm");
        udiskt_free(disk);
    }
    g_slist_free(temps);
}

#if HAS_LIBSENSORS
static const struct libsensors_feature_type {
    const char *type_name;
    const char *icon;
    const char *unit;
    sensors_subfeature_type input;
} libsensors_feature_types[SENSORS_FEATURE_MAX] = {
    [SENSORS_FEATURE_FAN] = {"Fan Speed", "fan", "RPM",
                             SENSORS_SUBFEATURE_FAN_INPUT},
    [SENSORS_FEATURE_TEMP] = {"Temperature", "therm", "\302\260C",
                              SENSORS_SUBFEATURE_TEMP_INPUT},
    [SENSORS_FEATURE_POWER] = {"Power", "bolt", "W",
                               SENSORS_SUBFEATURE_POWER_INPUT},
    [SENSORS_FEATURE_CURR] = {"Current", "bolt", "A",
                              SENSORS_SUBFEATURE_CURR_INPUT},
    [SENSORS_FEATURE_IN] = {"Voltage", "bolt", "V",
                            SENSORS_SUBFEATURE_IN_INPUT},
    [SENSORS_FEATURE_VID] = {"CPU Voltage", "bolt", "V",
                            SENSORS_SUBFEATURE_VID},
};
static gboolean libsensors_initialized;

static int read_sensors_libsensors(void) {
    char chip_name_buf[512];
    const sensors_chip_name *name;
    int chip_nr = 0;
    int added_sensors = 0;

    if (!libsensors_initialized)
        return 0;

    while ((name = sensors_get_detected_chips(NULL, &chip_nr))) {
        const struct sensors_feature *feat;
        int feat_nr = 0;

        sensors_snprintf_chip_name(chip_name_buf, 512, name);

        while ((feat = sensors_get_features(name, &feat_nr))) {
            const struct libsensors_feature_type *feat_descr;
            const struct sensors_subfeature *subfeat;
            double value;

            feat_descr = &libsensors_feature_types[feat->type];
            if (!feat_descr->type_name)
                continue;

            subfeat = sensors_get_subfeature(name, feat, feat_descr->input);
            if (!subfeat)
                continue;

            if (!sensors_get_value(name, subfeat->number, &value)) {
                char *label = sensors_get_label(name, feat);
                gchar *label_with_chip = g_strdup_printf("%s (%s)", label, chip_name_buf);

                add_sensor(feat_descr->type_name,
                           label_with_chip,
                           "libsensors",
                           value,
                           feat_descr->unit,
                           feat_descr->icon);

                 g_free(label_with_chip);
                g_free(label);

                added_sensors++;
            }
        }
    }

    return added_sensors;
}
#else
static int read_sensors_libsensors(void)
{
    return 0;
}
#endif

void scan_sensors_do(void) {
    keynumber=0;
    g_free(sensors);
    g_free(sensor_icons);
    g_free(last_group);
    last_group = NULL;
    sensors = g_strdup("");
    sensor_icons = g_strdup("");

    g_free(lginterval);
    lginterval = g_strdup("");

    if (read_sensors_libsensors() == 0) {
        read_sensors_hwmon();
        read_sensors_acpi();
        read_sensors_sys_thermal();
        read_sensors_omnibook();
    }

    read_sensors_ipmi();
    read_sensors_cpufreq();
    read_sensors_windfarm();
    read_sensors_udisks2();
    read_sensors_vram();
}

void sensor_init(void) {
#if HAS_LIBSENSORS
    libsensors_initialized = sensors_init(NULL) == 0;
#endif

    sensor_labels =
        g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
    sensor_compute = g_hash_table_new_full(g_str_hash, g_str_equal,
                                           g_free, sensor_compute_value_free);
}

void sensor_shutdown(void) {
#if HAS_LIBSENSORS
    sensors_cleanup();
#endif

    g_hash_table_destroy(sensor_labels);
    g_hash_table_destroy(sensor_compute);
}

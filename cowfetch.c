#define _DEFAULT_SOURCE
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <sys/utsname.h>

#define LEN 256
#define ROWS 7

static void distro(char *out) {
	FILE *f = fopen("/etc/os-release", "r");
	
	if(!f){
		f = fopen("/usr/lib/os-release", "r");
	}
	
	char line[LEN];
	
	snprintf(out, LEN, "unknown");
	
	if(!f){
		return;
	}
	
	while (fgets(line, sizeof line, f)){
		if(strncmp(line, "PRETTY_NAME=", 12) == 0){
			char *v = line + 12;
			v[strcspn(v, "\n")] = '\0';
			
			if(*v == '"' || *v == '\''){
				v++;
				v[strcspn(v, "\"'")] = '\0';
			}
			
			snprintf(out, LEN, "%s", v);
			break;
		}
	}
	
	fclose(f);
}

static void init_system(char *out){
	char comm[64] = "unknown";
	FILE *f;
	
	if(access("/run/systemd/system", F_OK) == 0){
		snprintf(out, LEN, "systemd");
		return;
	}
	
	if(access("/run/openrc", F_OK) == 0){
		snprintf(out, LEN, "openrc");
		return;
	}
	
	f = fopen("/proc/1/comm", "r");
	if(f){
		if(fgets(comm, sizeof comm, f)) {
			comm[strcspn(comm, "\n")] = '\0';
		}
		
		fclose(f);
	}
	
	if(strcmp(comm, "init") == 0 && access("/etc/inittab", F_OK) == 0){
		snprintf(out, LEN, "sysvinit (or sysvinit like init)");
	}
	else{
		snprintf(out, LEN, "%s", comm);
	}
}

static void add_part(char *out, long n, const char *unit){
	size_t used = strlen(out);

	if(n > 0){
		snprintf(out + used, LEN - used, "%s%ld %s%s", used ? ", " : "", n, unit, n == 1 ? "" : "s");
	}
}

static void uptime(char *out){
	FILE *f = fopen("/proc/uptime", "r");
	double secs;

	snprintf(out, LEN, "unknown");
	
	if(!f){
		return;
	}
	
	if(fscanf(f, "%lf", &secs) == 1){
		long s = (long)secs;
		out[0] = '\0';
		
		if(s < 60){
			snprintf(out, LEN, "%ld second%s", s, s == 1 ? "" : "s");
		}
		else{
			add_part(out, s / 86400, "day");
			add_part(out, s % 86400 / 3600, "hour");
			add_part(out, s % 3600 / 60, "min");
		}
	}
	
	fclose(f);
}

static const char *base_env(const char *name){
	const char *v = getenv(name);
	
	if(!v || !*v){
		return NULL;
	}
	
	const char *slash = strrchr(v, '/');
	return slash ? slash + 1 : v;
}

static int is_xlibre(void){
	FILE *p = popen("X -version 2>&1", "r");
	char line[LEN];
	int found = 0;

	if(!p) {
		return 0;
	}
	
	while (fgets(line, sizeof line, p)) {
		for (char *c = line; *c; c++) {
			if(strncasecmp(c, "xlibre", 6) == 0){
				found = 1;
			}
		}
	}
	
	pclose(p);
	return found;
}

static const char *display(void){
	const char *type = getenv("XDG_SESSION_TYPE");

	if(getenv("WAYLAND_DISPLAY") || (type && strcmp(type, "wayland") == 0)){
		return "wayland";
	}
	
	if(getenv("DISPLAY") || (type && strcmp(type, "x11") == 0)){
		return is_xlibre() ? "xlibre" : "x11";
	}
	
	return "none (tty)";
}

static void border(char c, int width){
	putchar(' ');
	
	for (int i = 0; i < width + 2; i++) {
		putchar(c);
	}
	
	putchar('\n');
}

int main(void){
	struct utsname u;
	
	char os[LEN], init[LEN], up[LEN], rows[ROWS][LEN + 16];
	char kernel[LEN] = "unknown";
	
	const char *editor = base_env("VISUAL");
	const char *shell = base_env("SHELL");
	
	int width = 0;

	if(!editor) {
		editor = base_env("EDITOR");
	}
	
	if(uname(&u) == 0) {
		snprintf(kernel, sizeof kernel, "%.*s", (int)strspn(u.release, "0123456789."), u.release);
	}
	
	distro(os);
	init_system(init);
	uptime(up);

	snprintf(rows[0], sizeof rows[0], "distro:  %s", os);
	snprintf(rows[1], sizeof rows[1], "kernel:  %s", kernel);
	snprintf(rows[2], sizeof rows[2], "init:    %s", init);
	snprintf(rows[3], sizeof rows[3], "uptime:  %s", up);
	snprintf(rows[4], sizeof rows[4], "editor:  %s", editor ? editor : "not set");
	snprintf(rows[5], sizeof rows[5], "shell:   %s", shell ? shell : "unknown");
	snprintf(rows[6], sizeof rows[6], "display: %s", display());

	for (int i = 0; i < ROWS; i++) {
		for (char *c = rows[i]; *c; c++) {
			*c = (char)tolower((unsigned char)*c);
		}
		
		int n = (int)strlen(rows[i]);
		
		if(n > width) {
			width = n;
		}
	}

	border('_', width);
	
	for (int i = 0; i < ROWS; i++) {
		printf("| %-*s |\n", width, rows[i]);
	}
	
	border('-', width);
	puts("        \\   ^__^\n"
	     "         \\  (oo)\\_______\n"
	     "            (__)\\       )\\/\\\n"
	     "                ||----w |\n"
	     "                ||     ||");
	return 0;
}

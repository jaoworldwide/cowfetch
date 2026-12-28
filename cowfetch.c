#define _DEFAULT_SOURCE
#include <ctype.h>
#include <pwd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/utsname.h>

#define LEN 256
#define ROWS 8
#define MAXROWS 32
#define WIDE (LEN * 2)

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

static int mentions_xlibre(FILE *f){
	char line[LEN];
	
	while(fgets(line, sizeof line, f)){
		if(strcasestr(line, "xlibre")){
			return 1;
		}
	}
	
	return 0;
}
 
static int is_xlibre(void){
	const char *dpy = getenv("DISPLAY");
	const char *home = getenv("HOME");
	const char *colon = dpy ? strchr(dpy, ':') : NULL;
	char paths[2][LEN];
	
	int num = colon ? atoi(colon + 1) : 0;
	struct stat st;
	time_t newest = 0;
	
	int best = -1;
	int found = 0;
	FILE *f;
	
	snprintf(paths[0], LEN, "/var/log/Xorg.%d.log", num);
	snprintf(paths[1], LEN, "%s/.local/share/xorg/Xorg.%d.log", home ? home : "", num);
	
	for(int i = 0; i < 2; i++){
		if(access(paths[i], R_OK) == 0 && stat(paths[i], &st) == 0 && st.st_mtime > newest){
			newest = st.st_mtime;
			best = i;
		}
	}
	
	if(best >= 0 && (f = fopen(paths[best], "r"))){
		found = mentions_xlibre(f);
		fclose(f);
		return found;
	}
	
	f = popen("{ /usr/libexec/Xorg -version; /usr/lib/xorg/Xorg -version; X -version; } 2>&1", "r");
	if(f){
		found = mentions_xlibre(f);
		pclose(f);
	}
	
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

static void border(FILE *out, char c, int width){
	fputc(' ', out);
	
	for (int i = 0; i < width + 2; i++) {
		fputc(c, out);
	}
	
	fputc('\n', out);
}

static const char *keys[ROWS] = {
	"user",
	"distro",
	"kernel",
	"init",
	"uptime",
	"editor",
	"shell",
	"display"
};

static void append(char *out, const char *text){
	size_t used = strlen(out);
	
	snprintf(out + used, WIDE - used, "%s", text);
}

static void run_command(char *out, const char *cmd){
	FILE *p = popen(cmd, "r");
	char line[LEN];
	
	if(!p){
		return;
	}
	
	if(fgets(line, sizeof line, p)){
		line[strcspn(line, "\n")] = '\0';
		append(out, line);
	}
	
	while(fgets(line, sizeof line, p)){}
	
	pclose(p);
}

static void expand(char *out, char *text){
	size_t len = strlen(text);
	
	if(len >= 2 && text[0] == '"' && text[len - 1] == '"'){
		text[len - 1] = '\0';
		text++;
	}
	
	out[0] = '\0';
	
	while(*text){
		if(strncmp(text, "$(", 2) == 0){
			char *end = text + 2;
			int depth = 1;
			
			while(*end){
				if(*end == '('){
					depth++;
				}
				else if(*end == ')' && --depth == 0){
					break;
				}
				
				end++;
			}
			
			if(depth == 0){
				*end = '\0';
				run_command(out, text + 2);
				text = end + 1;
				
				continue;
			}
		}
		
		char one[2] = { *text++, '\0' };
		append(out, one);
	}
}

/*
 * text logos from ufetch
 * Copyright (c) 2018 Joe Schillinger <me@schil.li>
 *
 * Permission to use, copy, modify, and distribute this software for any
 * purpose with or without fee is hereby granted, provided that the above
 * copyright notice and this permission notice appear in all copies.
 *
 * THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL WARRANTIES
 * WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED WARRANTIES OF
 * MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR
 * ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES OR ANY DAMAGES
 * WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS, WHETHER IN AN
 * ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION, ARISING OUT OF
 * OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS SOFTWARE.
 */
struct logo {
	const char *name;
	const char *art;
};

static const struct logo logos[] = {
	{ "alpine",
	  "     /\\ /\\\n"
	  "    // \\  \\\n"
	  "   //   \\  \\\n"
	  "  ///    \\  \\\n"
	  "  //      \\  \\\n"
	  "           \\  \\\n"
	  "            \\\n"
	},
	{ "arch",
	  "        /\\\n"
	  "       /^^\\\n"
	  "      /\\   \\\n"
	  "     /  __  \\\n"
	  "    /  (  )  \\\n"
	  "   / __|  |__\\\\\n"
	  "  ///        \\\\\\\n"
	},
	{ "crux",
	  "      ___\n"
	  "     (.· |\n"
	  "     (<> |\n"
	  "    / __  \\\n"
	  "   ( /  \\ /|\n"
	  "  _/\\ __)/_)\n"
	  "  \\/-____\\/\n"
	},
	{ "debian",
	  "    _____\n"
	  "   /  __ \\\n"
	  "  |  /    |\n"
	  "  |  \\___-\n"
	  "  -_\n"
	  "    --_\n"
	},
	{ "fedora",
	  "       _____\n"
	  "      /   __/\n"
	  "     |  /\n"
	  "    _|  |_\n"
	  "   |_    _|\n"
	  "     |  |\n"
	  "   __/  |\n"
	  "  /____/\n"
	},
	{ "freebsd",
	  "   _  _____  _\n"
	  "  / \\`     `/ \\\n"
	  "  \\/       (__/\n"
	  "  |           |\n"
	  "  |           |\n"
	  "   \\         /\n"
	  "    `-_____-`\n"
	},
	{ "gentoo",
	  "     .-----.\n"
	  "   .`    _  `.\n"
	  "   `.   (_)   `.\n"
	  "     `.        /\n"
	  "    .`       .`\n"
	  "   /       .`\n"
	  "   \\____.-`\n"
	},
	{ "linux",
	  "      ___\n"
	  "     (.. \\\n"
	  "     (<> |\n"
	  "    //  \\ \\\n"
	  "   ( |  | /|\n"
	  "  _/\\ __)/_)\n"
	  "  \\/-____\\/\n"
	},
	{ "macos",
	  "         (/\n"
	  "    .---__--.\n"
	  "   /         \\\n"
	  "  |         /\n"
	  "  |         \\_\n"
	  "   \\         /\n"
	  "    `._.-._.`\n"
	},
	{ "manjaro",
	  "  ||||||||| ||||\n"
	  "  ||||||||| ||||\n"
	  "  ||||      ||||\n"
	  "  |||| |||| ||||\n"
	  "  |||| |||| ||||\n"
	  "  |||| |||| ||||\n"
	  "  |||| |||| ||||\n"
	},
	{ "openbsd",
	  "       _____\n"
	  "     \\-     -/\n"
	  "  \\_/         \\\n"
	  "  |        O O |\n"
	  "  |_  <   )  3 )\n"
	  "  / \\         /\n"
	  "     /-_____-\\\n"
	},
	{ "raspbian",
	  "    __  __\n"
	  "   (_\\)(/_)\n"
	  "   (_(__)_)\n"
	  "  (_(_)(_)_)\n"
	  "   (_(__)_)\n"
	  "     (__)\n"
	},
	{ "void",
	  "      _______\n"
	  "      \\_____ `-\n"
	  "   /\\   ___ `- \\\n"
	  "  | |  /   \\  | |\n"
	  "  | |  \\___/  | |\n"
	  "   \\ `-_____  \\/\n"
	  "    `-______\\\n"
	},
};

static char logo[LEN] = "none";

static int load_config(char rows[][WIDE], char lines[][WIDE]){
	const char *home = getenv("HOME");
	char path[LEN], line[WIDE];
	int count = 0;
	FILE *f;
	
	snprintf(path, sizeof path, "%s/.cfrc", home ? home : "");
	f = fopen(path, "r");
	
	if(!f){
		for(int i = 0; i < ROWS; i++){
			snprintf(lines[i], WIDE, "%s", rows[i]);
		}
		return ROWS;
	}
	
	while(count < MAXROWS && fgets(line, sizeof line, f)){
		char key[LEN];
		
		line[strcspn(line, "\n")] = '\0';
		char *start = line + strspn(line, " \t");
		
		if(sscanf(start, "%255s", key) != 1 || key[0] == '#'){
			continue;
		}
		
		if(strcmp(key, "logo") == 0){
			sscanf(start + 4, "%255s", logo);
			continue;
		}
		
		if(strcmp(key, "print") == 0){
			char *text = start + 5;
			
			if(*text){
				text++;
			}
			
			expand(lines[count++], text);
			continue;
		}
		
		int i = 0;
		while(i < ROWS && strcmp(key, keys[i]) != 0){
			i++;
		}
		
		if(i < ROWS){
			snprintf(lines[count++], WIDE, "%s", rows[i]);
		}
		else{
			fprintf(stderr, "cowfetch: unknown option in .cfrc: %s\n", key);
		}
	}
	
	fclose(f);
	return count;
}

static const char *find_logo(const char *id){
	const char *name = strcmp(logo, "auto") == 0 ? id : logo;
	const char *fallback = NULL;
	int count = sizeof logos / sizeof logos[0];
	
	if(strcmp(name, "none") == 0 || strcmp(name, "cow") == 0){
		return NULL;
	}
	
	for(int i = 0; i < count; i++){
		if(strcmp(logos[i].name, name) == 0){
			return logos[i].art;
		}
		if(strcmp(logos[i].name, "linux") == 0){
			fallback = logos[i].art;
		}
	}
	
	if(strcmp(logo, "auto") == 0){
		return fallback;
	}
	
	fprintf(stderr, "cowfetch: unknown logo: %s\n", name);
	return NULL;
}

/* width on screen: skip utf-8 continuation bytes */
static int columns(const char *s, int len){
	int n = 0;
	
	for(int i = 0; i < len; i++){
		if((s[i] & 0xc0) != 0x80){
			n++;
		}
	}
	
	return n;
}

/* put the logo in front of the info lines, returns the new line count */
static int add_logo(char lines[][WIDE], int count, const char *art){
	int width = 0;
	
	for(const char *p = art; *p; ){
		int len = (int)strcspn(p, "\n");
		int w = columns(p, len);
		
		if(w > width){
			width = w;
		}
		p += len + (p[len] == '\n');
	}
	
	for(int i = 0; i < MAXROWS && (*art || i < count); i++){
		int len = (int)strcspn(art, "\n");
		char row[WIDE];
		
		snprintf(row, sizeof row, "%.*s%*s%.400s", len, art, width - columns(art, len) + 3, "", i < count ? lines[i] : "");
		snprintf(lines[i], WIDE, "%s", row);
		
		art += len + (art[len] == '\n');
		
		if(i >= count){
			count = i + 1;
		}
	}
	
	return count;
}

/* the ID= field of os-release, used by "logo auto" */
static void distro_id(char *out){
	FILE *f = fopen("/etc/os-release", "r");
	char line[LEN];
	
	snprintf(out, LEN, "linux");
	
	if(!f){
		return;
	}
	
	while(fgets(line, sizeof line, f)){
		if(strncmp(line, "ID=", 3) == 0){
			char *v = line + 3 + (line[3] == '"');
			v[strcspn(v, "\"\n")] = '\0';
			
			snprintf(out, LEN, "%s", v);
			break;
		}
	}
	
	fclose(f);
}

static void balloon(FILE *out, char lines[][WIDE], int count, int width){
	border(out, '_', width);
	
	if(count == 0){
		fprintf(out, "< %-*s >\n", width, "");
	}
	
	for(int i = 0; i < count; i++){
		char left = '|', right = '|';
		
		if(count == 1){
			left = '<';
			right = '>';
		}
		else if(i == 0){
			left = '/';
			right = '\\';
		}
		else if(i == count - 1){
			left = '\\';
			right = '/';
		}
		
		int pad = width - columns(lines[i], (int)strlen(lines[i]));
		
		fprintf(out, "%c %s%*s %c\n", left, lines[i], pad, "", right);
	}
	
	border(out, '-', width);
}

int main(void){
	struct utsname u;
	
	char os[LEN], init[LEN], up[LEN], rows[ROWS][WIDE], lines[MAXROWS][WIDE];
	char kernel[LEN] = "unknown";
	
	const char *editor = base_env("VISUAL");
	const char *shell = base_env("SHELL");
	
	int width = 0;

	if(!editor) {
		editor = base_env("EDITOR");
	}
	
	int has_uname = uname(&u) == 0;
	
	if(has_uname) {
		snprintf(kernel, sizeof kernel, "%.*s", (int)strspn(u.release, "0123456789."), u.release);
	}
	
	distro(os);
	init_system(init);
	uptime(up);

	struct passwd *pw = getpwuid(getuid());
	
	snprintf(rows[0], sizeof rows[0], "%s@%s", pw ? pw->pw_name : "unknown", has_uname ? u.nodename : "unknown");
	snprintf(rows[1], sizeof rows[1], "distro:  %s", os);
	snprintf(rows[2], sizeof rows[2], "kernel:  %s", kernel);
	snprintf(rows[3], sizeof rows[3], "init:    %s", init);
	snprintf(rows[4], sizeof rows[4], "uptime:  %s", up);
	snprintf(rows[5], sizeof rows[5], "editor:  %s", editor ? editor : "not set");
	snprintf(rows[6], sizeof rows[6], "shell:   %s", shell ? shell : "unknown");
	snprintf(rows[7], sizeof rows[7], "display: %s", display());

	int count = load_config(rows, lines);
	
	for (int i = 0; i < count; i++) {
		for (char *c = lines[i]; *c; c++) {
			if(iscntrl((unsigned char)*c)) {
				*c = ' ';
			}
			
			*c = (char)tolower((unsigned char)*c);
		}
	}
	
	char id[LEN];
	distro_id(id);
	
	const char *art = find_logo(id);
	
	if(art){
		count = add_logo(lines, count, art);
	}
	
	for(int i = 0; i < count; i++){
		int n = columns(lines[i], (int)strlen(lines[i]));
		
		if(n > width){
			width = n;
		}
	}
	
	balloon(stdout, lines, count, width);
	puts("        \\   ^__^\n"
	     "         \\  (oo)\\_______\n"
	     "            (__)\\       )\\/\\\n"
	     "                ||----w |\n"
	     "                ||     ||");
	return 0;
}

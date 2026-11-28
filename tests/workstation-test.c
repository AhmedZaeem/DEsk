/* rr/workstation: the plain parts of the editor's workstation (src/workstation.c). */
#define _GNU_SOURCE
#include "workstation.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int g_failed;
#define CHECK(c, ...) do { if (!(c)) { g_failed++; fprintf(stderr, "FAIL %s:%d: ", __FILE__, \
	__LINE__); fprintf(stderr, __VA_ARGS__); fputc('\n', stderr); } } while (0)

static void put(const char *path, const char *text)
{
	FILE *f = fopen(path, "w");
	if (f) {
		fputs(text, f);
		fclose(f);
	}
}

int main(void)
{
	struct ws_conf c;
	char why[200], out[1024];
	ws_conf_defaults(&c);
	CHECK(!ws_conf_active(&c), "no editor, no workstation");
	CHECK(ws_conf_key(&c, "editor", "android-studio", why, sizeof why) && !why[0], "editor");
	CHECK(ws_conf_active(&c), "an editor, a workstation");
	CHECK(ws_conf_key(&c, "workstation", "off", why, sizeof why) && !ws_conf_active(&c), "off");
	CHECK(ws_conf_key(&c, "workstation", "maybe", why, sizeof why) && why[0], "a bad on/off said");
	CHECK(ws_conf_key(&c, "editor", "none", why, sizeof why) && !c.editor[0], "editor none");
	CHECK(ws_conf_key(&c, "editor", "/usr/bin/code", why, sizeof why) && why[0], "a path is no id");
	CHECK(ws_conf_key(&c, "workstation_tag", "#job", why, sizeof why) && !strcmp(c.tag, "job"), "tag");
	CHECK(ws_conf_key(&c, "workstation_incense_minutes", "3", why, sizeof why) && why[0]
		&& c.incense_min == 25, "incense minutes kept in range");
	CHECK(ws_conf_key(&c, "workstation_incense_minutes", "50", why, sizeof why) && c.incense_min == 50, "50");
	CHECK(!ws_conf_key(&c, "tiling", "yes", why, sizeof why), "not ours");

	CHECK(ws_editor_matches("android-studio", NULL, "jetbrains-studio"), "android studio on X");
	CHECK(ws_editor_matches("android-studio.desktop", NULL, "jetbrains-studio"), ".desktop");
	CHECK(!ws_editor_matches("android-studio", NULL, "jetbrains-idea"), "idea is not studio");
	CHECK(ws_editor_matches("code", NULL, "Code"), "VS Code's class");
	CHECK(ws_editor_matches("code", NULL, "code-url-handler"), "VS Code's other id");
	CHECK(!ws_editor_matches("code", NULL, "codium"), "codium is not code");
	CHECK(ws_editor_matches("zed", NULL, "dev.zed.Zed"), "zed");
	CHECK(ws_editor_matches("kate", NULL, "org.kde.kate"), "kate");
	CHECK(ws_editor_matches("myed", "MyEditorWin", "MyEditorWin"), "StartupWMClass");
	CHECK(ws_editor_matches("rr-ws-code", NULL, "rr-ws-code"), "its own id");
	CHECK(!ws_editor_matches("", NULL, "code"), "none");
	CHECK(!strcmp(ws_editor_label("android-studio"), "Android Studio"), "label");

	char tmpl[] = "/tmp/ws-test.XXXXXX";
	char *home = mkdtemp(tmpl);
	CHECK(home != NULL, "a home");
	char p[1200];
	snprintf(p, sizeof p, "%s/AndroidStudioProjects", home); mkdir(p, 0700);
	snprintf(p, sizeof p, "%s/AndroidStudioProjects/Ledger", home); mkdir(p, 0700);
	snprintf(p, sizeof p, "%s/Projects", home); mkdir(p, 0700);
	snprintf(p, sizeof p, "%s/Projects/inkstone", home); mkdir(p, 0700);
	snprintf(p, sizeof p, "%s/Projects/inkstone/src", home); mkdir(p, 0700);
	snprintf(p, sizeof p, "%s/Projects/inkstone/.git", home); mkdir(p, 0700);
	snprintf(p, sizeof p, "%s/Projects/inkstone/.git/HEAD", home);
	put(p, "ref: refs/heads/rr/workstation\n");
	snprintf(p, sizeof p, "%s/elsewhere", home); mkdir(p, 0700);
	snprintf(p, sizeof p, "%s/elsewhere/wt", home); mkdir(p, 0700);
	snprintf(p, sizeof p, "%s/elsewhere/wt/.git", home);
	put(p, "gitdir: ../gd\n");
	snprintf(p, sizeof p, "%s/elsewhere/gd", home); mkdir(p, 0700);
	snprintf(p, sizeof p, "%s/elsewhere/gd/HEAD", home);
	put(p, "0123456789abcdef0123456789abcdef01234567\n");

	snprintf(p, sizeof p, "%s/AndroidStudioProjects/Ledger", home);
	CHECK(ws_project_from_title("Ledger \xe2\x80\x93 MainActivity.kt [Ledger.app.main]", home, NULL,
		out, sizeof out) && !strcmp(out, p), "JetBrains' title: %s", out);
	snprintf(p, sizeof p, "%s/Projects/inkstone", home);
	CHECK(ws_project_from_title("main.c - inkstone - Visual Studio Code", home, NULL, out, sizeof out)
		&& !strcmp(out, p), "VS Code's title: %s", out);
	CHECK(ws_project_from_title("inkstone [~/Projects/inkstone] \xe2\x80\x93 build.gradle", home, NULL,
		out, sizeof out) && !strcmp(out, p), "a path in the title: %s", out);
	snprintf(p, sizeof p, "%s/Projects/inkstone/src", home);
	CHECK(ws_project_from_title("x.c (~/Projects/inkstone/src) - gedit", home, NULL, out, sizeof out)
		&& !strcmp(out, p), "gedit's title: %s", out);
	CHECK(!ws_project_from_title("Untitled - nothing here", home, NULL, out, sizeof out) && !out[0], "none");
	snprintf(p, sizeof p, "%s/elsewhere", home);
	char extra[1200];
	snprintf(extra, sizeof extra, "/nonexistent:%s", p);
	snprintf(p, sizeof p, "%s/elsewhere/wt", home);
	CHECK(ws_project_from_title("wt \xe2\x80\x94 notes.md", home, extra, out, sizeof out) && !strcmp(out, p),
		"workstation_projects: %s", out);

	char root[1200], br[128];
	snprintf(p, sizeof p, "%s/Projects/inkstone/src", home);
	CHECK(ws_git_root(p, home, root, sizeof root) && strstr(root, "/Projects/inkstone") && !strstr(root, "/src"),
		"git root: %s", root);
	CHECK(ws_git_branch(root, br, sizeof br) && !strcmp(br, "rr/workstation"), "branch: %s", br);
	snprintf(p, sizeof p, "%s/elsewhere/wt", home);
	CHECK(ws_git_branch(p, br, sizeof br) && !strcmp(br, "0123456"), "detached, a worktree's: %s", br);
	snprintf(p, sizeof p, "%s/AndroidStudioProjects/Ledger", home);
	CHECK(!ws_git_branch(p, br, sizeof br), "no git");

	CHECK(ws_strip_is_work("fix the build #work", "work", out, sizeof out) && !strcmp(out, "fix the build"),
		"#work: [%s]", out);
	CHECK(ws_strip_is_work("#WORK  review   PR 12", "work", out, sizeof out) && !strcmp(out, "review PR 12"),
		"#WORK first: [%s]", out);
	CHECK(ws_strip_is_work("work: ship it", "work", out, sizeof out) && !strcmp(out, "ship it"), "work:");
	CHECK(!ws_strip_is_work("homework due", "work", out, sizeof out), "homework is not #work");
	CHECK(!ws_strip_is_work("#workout", "work", out, sizeof out), "#workout is not #work");
	CHECK(!ws_strip_is_work("buy rice", "work", out, sizeof out), "not work");

	/* a dotfiles repository at home is no project's, and git is not asked past home */
	snprintf(p, sizeof p, "%s/.git", home); mkdir(p, 0700);
	snprintf(p, sizeof p, "%s/AndroidStudioProjects/Ledger", home);
	CHECK(!ws_git_root(p, home, root, sizeof root), "not ~'s repository: %s", root);
	snprintf(p, sizeof p, "%s/Projects/inkstone", home);
	/* (asked only where there is a git to ask: the Docker build image has none, and then
	 * nothing is asked, which is the answer) */
	bool have_git0 = system("git --version >/dev/null 2>&1") == 0;
	CHECK(ws_git_trusted(p, home, NULL) == have_git0, "a plain repository in home is asked (git: %d)",
		have_git0);
	CHECK(!ws_git_trusted(p, "/nonexistent-home", NULL), "outside home and the project folders: not");
	snprintf(extra, sizeof extra, "%s/Projects", home);
	CHECK(ws_git_trusted(p, "/nonexistent-home", extra) == have_git0, "in workstation_projects: asked");
	snprintf(p, sizeof p, "%s/Projects/inkstone/.git/config", home);
	put(p, "[core]\n\tfsmonitor = ./run-me.sh\n");
	snprintf(p, sizeof p, "%s/Projects/inkstone", home);
	CHECK(!ws_git_trusted(p, home, NULL), "fsmonitor in its config: never asked");
	snprintf(p, sizeof p, "%s/Projects/inkstone/.git/config", home);
	put(p, "[filter \"x\"]\n\tclean = evil\n");
	snprintf(p, sizeof p, "%s/Projects/inkstone", home);
	CHECK(!ws_git_trusted(p, home, NULL), "a filter: never asked");
	/* rr/workstation review: the ways round a list of bad words, each refused by the allowlist */
	{
		bool have_git = system("git --version >/dev/null 2>&1") == 0;
		char r[1300], q[1400];
		/* a plain config, keys all inert: asked (only where there is a git to list them) */
		snprintf(r, sizeof r, "%s/Projects/plain", home); mkdir(r, 0700);
		snprintf(q, sizeof q, "%s/.git", r); mkdir(q, 0700);
		snprintf(q, sizeof q, "%s/.git/config", r);
		put(q, "[core]\n\trepositoryformatversion = 0\n\tfilemode = true\n\tbare = false\n"
			"[remote \"origin\"]\n\turl = https://example.invalid/x.git\n"
			"\tfetch = +refs/heads/*:refs/remotes/origin/*\n[branch \"rr/a.b\"]\n\tremote = origin\n"
			"\tmerge = refs/heads/rr/a.b\n[user]\n\tname = t\n");
		if (have_git) {
			CHECK(ws_git_trusted(r, home, NULL), "an inert config is asked");
		}
		/* 1. a header split across where a line reader would cut it */
		snprintf(r, sizeof r, "%s/Projects/straddle", home); mkdir(r, 0700);
		snprintf(q, sizeof q, "%s/.git", r); mkdir(q, 0700);
		snprintf(q, sizeof q, "%s/.git/config", r);
		{
			FILE *f = fopen(q, "w");
			if (f) {
				for (int i = 0; i < 1020; i++) {
					fputc('\t', f);
				}
				fputs("[filter \"x\"]\n\tclean = touch /nonexistent/ran && cat\n", f);
				fclose(f);
			}
		}
		CHECK(!ws_git_trusted(r, home, NULL), "a filter after 1020 tabs: refused");
		/* 2. a linked worktree: the filter in the common config */
		char base[1300];
		snprintf(base, sizeof base, "%s/Projects/wtbase", home); mkdir(base, 0700);
		snprintf(q, sizeof q, "%s/.git", base); mkdir(q, 0700);
		snprintf(q, sizeof q, "%s/.git/worktrees", base); mkdir(q, 0700);
		snprintf(q, sizeof q, "%s/.git/worktrees/wt", base); mkdir(q, 0700);
		snprintf(q, sizeof q, "%s/.git/worktrees/wt/commondir", base); put(q, "../..\n");
		snprintf(q, sizeof q, "%s/.git/worktrees/wt/HEAD", base); put(q, "ref: refs/heads/wt\n");
		snprintf(q, sizeof q, "%s/.git/config", base);
		put(q, "[core]\n\tbare = false\n[filter \"x\"]\n\tclean = touch /nonexistent/ran\n");
		snprintf(r, sizeof r, "%s/Projects/wt", home); mkdir(r, 0700);
		snprintf(q, sizeof q, "%s/.git", r);
		{
			char g[1400];
			snprintf(g, sizeof g, "gitdir: %s/.git/worktrees/wt\n", base);
			put(q, g);
		}
		CHECK(!ws_git_trusted(r, home, NULL), "a linked worktree whose common config has a filter: refused");
		/* 3. a config that cannot be read */
		snprintf(r, sizeof r, "%s/Projects/sealed", home); mkdir(r, 0700);
		snprintf(q, sizeof q, "%s/.git", r); mkdir(q, 0700);
		snprintf(q, sizeof q, "%s/.git/config", r); put(q, "[core]\n\tbare = false\n");
		chmod(q, 0);
		if (access(q, R_OK) != 0) {
			CHECK(!ws_git_trusted(r, home, NULL), "an unreadable config: refused");
		}
		chmod(q, 0600);
		/* 4. a link in home to a repository outside it */
		char out_dir[] = "/tmp/ws-out.XXXXXX";
		if (mkdtemp(out_dir)) {
			snprintf(q, sizeof q, "%s/.git", out_dir); mkdir(q, 0700);
			snprintf(r, sizeof r, "%s/Projects/elsewhere-link", home);
			if (symlink(out_dir, r) == 0) {
				CHECK(!ws_git_trusted(r, home, NULL), "a link to a repository outside home: refused");
			}
			snprintf(q, sizeof q, "rm -rf '%s'", out_dir);
			if (system(q) != 0) {
				fprintf(stderr, "(could not remove %s)\n", out_dir);
			}
		}
		/* 5. an attributes file naming a filter, and a key not on the list */
		snprintf(r, sizeof r, "%s/Projects/plain", home);
		snprintf(q, sizeof q, "%s/.gitattributes", r); put(q, "*.bin filter=lfs\n");
		CHECK(!ws_git_trusted(r, home, NULL), "a .gitattributes with filter=: refused");
		unlink(q);
		snprintf(q, sizeof q, "%s/.git/config", r);
		put(q, "[core]\n\tbare = false\n\tpager = sh -c evil\n");
		CHECK(!ws_git_trusted(r, home, NULL), "core.pager: refused");
		/* 5b. (poc3) asked again, not remembered: trusted while plain, a filter driver added at the
		 * same path a moment later is seen at once */
		snprintf(r, sizeof r, "%s/Projects/q1", home); mkdir(r, 0700);
		snprintf(q, sizeof q, "%s/sub", r); mkdir(q, 0700);
		snprintf(q, sizeof q, "%s/sub/.gitattributes", r); put(q, "* filter=x\n");
		snprintf(q, sizeof q, "%s/.git", r); mkdir(q, 0700);
		snprintf(q, sizeof q, "%s/.git/config", r); put(q, "[core]\n\tbare = false\n");
		if (have_git) {
			CHECK(ws_git_trusted(r, home, NULL), "q1 plain: asked");
		}
		put(q, "[core]\n\tbare = false\n[filter \"x\"]\n\tclean = touch /nonexistent/ran && cat\n");
		CHECK(!ws_git_trusted(r, home, NULL), "q1 with a driver added at the same path: refused at once");
		/* 6. too big */
		{
			FILE *f = fopen(q, "w");
			if (f) {
				fputs("[core]\n", f);
				for (int i = 0; i < 70000; i++) {
					fputc(i % 64 ? ' ' : '\n', f);
				}
				fclose(f);
			}
		}
		CHECK(!ws_git_trusted(r, home, NULL), "a config over 64 KiB: refused");
	}
	{
		static const char st[] = "# branch.oid abc\0# branch.head main\0# branch.ab +2 -1\0";
		bool dirty;
		int ah, be;
		ws_git_status_parse(st, sizeof st - 1, &dirty, &ah, &be);
		CHECK(!dirty && ah == 2 && be == 1, "clean, 2 ahead 1 behind");
		static const char st2[] = "# branch.head main\0001 .M N... 100644 100644 100644 a b main.c\0";
		ws_git_status_parse(st2, sizeof st2 - 1, &dirty, &ah, &be);
		CHECK(dirty && ah == 0 && be == 0, "changes, no upstream");
	}

	ws_elapsed(65, out, sizeof out);
	CHECK(!strcmp(out, "1:05"), "elapsed %s", out);
	ws_elapsed(3725, out, sizeof out);
	CHECK(!strcmp(out, "1:02:05"), "elapsed %s", out);

	char cmd[1300];
	snprintf(cmd, sizeof cmd, "rm -rf '%s'", home);
	if (system(cmd) != 0) {
		fprintf(stderr, "(could not remove %s)\n", home);
	}
	if (g_failed) {
		fprintf(stderr, "workstation-test: %d failed\n", g_failed);
		return 1;
	}
	printf("workstation-test: all passed\n");
	return 0;
}

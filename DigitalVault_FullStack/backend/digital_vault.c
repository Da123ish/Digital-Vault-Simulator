#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#endif


#define RESET    "\033[0m"
#define BOLD     "\033[1m"
#define RED      "\033[1;31m"
#define GREEN    "\033[1;32m"
#define YELLOW   "\033[1;33m"
#define BLUE     "\033[1;34m"
#define MAGENTA  "\033[1;35m"
#define CYAN     "\033[1;36m"
#define WHITE    "\033[1;37m"
#define GRAY     "\033[0;90m"

#define MAX_ENTRIES  100
#define LEN          50
#define FILE_NAME    "vault.dat"
#define MAX_ATTEMPTS 3

typedef struct {
    char title[LEN];
    char username[LEN];
    char password[LEN];
} Entry;

static Entry vault[MAX_ENTRIES];
static int   count = 0;
static char  masterPass[LEN];
static int   apiMode = 0;
void ok(const char *msg)   { printf(GREEN  "  [+] %s" RESET "\n", msg); }
void err(const char *msg)  { printf(RED    "  [x] %s" RESET "\n", msg); }
void info(const char *msg) { printf(YELLOW "  [!] %s" RESET "\n", msg); }

void enableColors(void) {
#ifdef _WIN32
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    DWORD mode = 0;
    if (GetConsoleMode(h, &mode))
        SetConsoleMode(h, mode | 0x0004);   
#endif
}

void banner(void) {
    printf(CYAN);
    printf("  +=========================================+\n");
    printf("  |" MAGENTA "     DIGITAL VAULT SIMULATOR  " YELLOW "[LOCK]" CYAN "      |\n");
    printf("  |" GRAY "        Secure . Simple . Private" CYAN "        |\n");
    printf("  +=========================================+\n" RESET);
}

/* ---------- Helpers ---------- */

unsigned long hashString(const char *s) {          /* djb2 hash */
    unsigned long h = 5381;
    int c;
    while ((c = (unsigned char)*s++))
        h = ((h << 5) + h) + c;
    return h;
}

void xorCrypt(char *data, size_t n, const char *key) {
    size_t k = strlen(key);
    if (k == 0) return;
    for (size_t i = 0; i < n; i++)
        data[i] ^= key[i % k];
}

void readLine(const char *prompt, char *buf, int size) {
    printf(CYAN "  > %s" WHITE, prompt);
    if (fgets(buf, size, stdin) == NULL) {
        buf[0] = '\0';
        printf(RESET);
        return;
    }
    printf(RESET);
    size_t len = strlen(buf);
    if (len > 0 && buf[len - 1] == '\n') {
        buf[len - 1] = '\0';
    } else {
        int ch;                                    
        while ((ch = getchar()) != '\n' && ch != EOF);
    }
}

int readInt(const char *prompt) {
    char buf[20];
    readLine(prompt, buf, sizeof(buf));
    return atoi(buf);
}

int saveVault(void) {
    FILE *fp = fopen(FILE_NAME, "wb");
    if (!fp) {
        if (!apiMode) err("File Is Not Save!");
        return 0;
    }
    unsigned long h = hashString(masterPass);
    fwrite(&h, sizeof(h), 1, fp);
    fwrite(&count, sizeof(count), 1, fp);

    for (int i = 0; i < count; i++) {
        Entry tmp = vault[i];
        xorCrypt((char *)&tmp, sizeof(Entry), masterPass);
        fwrite(&tmp, sizeof(Entry), 1, fp);
    }
    fclose(fp);
    return 1;
}

int loadVault(const char *pass) {
    FILE *fp = fopen(FILE_NAME, "rb");
    if (!fp) return 0;

    unsigned long storedHash;
    int n;
    if (fread(&storedHash, sizeof(storedHash), 1, fp) != 1 ||
        fread(&n, sizeof(n), 1, fp) != 1) {
        fclose(fp);
        return 0;
    }
    if (storedHash != hashString(pass) || n < 0 || n > MAX_ENTRIES) {
        fclose(fp);
        return 0;
    }

    count = 0;
    for (int i = 0; i < n; i++) {
        Entry tmp;
        if (fread(&tmp, sizeof(Entry), 1, fp) != 1) break;
        xorCrypt((char *)&tmp, sizeof(Entry), pass);
        tmp.title[LEN - 1] = tmp.username[LEN - 1] = tmp.password[LEN - 1] = '\0';
        vault[count++] = tmp;
    }
    fclose(fp);
    return 1;
}


int login(void) {
    FILE *fp = fopen(FILE_NAME, "rb");

    if (!fp) {                                    
        info("Enter New Vault Password.");
        char p1[LEN], p2[LEN];
        while (1) {
            readLine("New master password: ", p1, LEN);
            if (strlen(p1) < 4) {
                err("Enter Manimum 4 Character.");
                continue;
            }
            readLine("Confirm password   : ", p2, LEN);
            if (strcmp(p1, p2) == 0) break;
            err("Entry NO.");
        }
        strcpy(masterPass, p1);
        count = 0;
        saveVault();
        ok("Vault Create Successfull!");
        return 1;
    }
    fclose(fp);

    for (int attempt = 1; attempt <= MAX_ATTEMPTS; attempt++) {
        char p[LEN];
        readLine("Master password: ", p, LEN);
        if (loadVault(p)) {
            strcpy(masterPass, p);
            ok("Access granted! Welcome back.");
            return 1;
        }
        printf(RED "  [x] Galat password (%d/%d)" RESET "\n", attempt, MAX_ATTEMPTS);
    }
    printf(RED BOLD "\n  *** VAULT LOCKED! Wrong Attemp. ***" RESET "\n");
    return 0;
}

void addEntry(void) {
    if (count >= MAX_ENTRIES) {
        err("Vault Is Full!");
        return;
    }
    Entry e;
    readLine("Title (e.g. Gmail): ", e.title, LEN);
    if (strlen(e.title) == 0) {
        err("Title Can't be Empty.");
        return;
    }
    readLine("Username          : ", e.username, LEN);
    readLine("Password          : ", e.password, LEN);

    vault[count++] = e;
    saveVault();
    ok("Entry Done.");
}

void listEntries(void) {
    if (count == 0) {
        info("Empty.");
        return;
    }
    printf("\n" BLUE "  %-4s %-20s %-20s %s" RESET "\n", "No.", "Title", "Username", "Password");
    printf(GRAY "  --------------------------------------------------------" RESET "\n");
    for (int i = 0; i < count; i++) {
        printf("  " YELLOW "%-4d" GREEN " %-20s" CYAN " %-20s" RED " ********" RESET "\n",
               i + 1, vault[i].title, vault[i].username);
    }
}

void searchEntry(void) {
    char key[LEN];
    readLine("Search title: ", key, LEN);
    int found = 0;
    for (int i = 0; i < count; i++) {
        if (strstr(vault[i].title, key)) {
            printf("  " YELLOW "%d)" GREEN " %s" GRAY " | " CYAN "%s" RESET "\n",
                   i + 1, vault[i].title, vault[i].username);
            found = 1;
        }
    }
    if (!found) info("Entry Not Found.");
}

void revealPassword(void) {
    listEntries();
    if (count == 0) return;
    int n = readInt("Entry number: ");
    if (n < 1 || n > count) {
        err("Invalid number.");
        return;
    }
    char p[LEN];
    readLine("Wrong Password Try Again: ", p, LEN);
    if (strcmp(p, masterPass) != 0) {
        err("Wrong Master Password!");
        return;
    }
    printf("\n" MAGENTA "  ---- Entry Details ----" RESET "\n");
    printf(WHITE "  Title : " GREEN "%s" RESET "\n", vault[n - 1].title);
    printf(WHITE "  User  : " CYAN  "%s" RESET "\n", vault[n - 1].username);
    printf(WHITE "  Pass  : " YELLOW "%s" RESET "\n", vault[n - 1].password);
}

void deleteEntry(void) {
    listEntries();
    if (count == 0) return;
    int n = readInt("Delete Entry number: ");
    if (n < 1 || n > count) {
        err("Invalid number.");
        return;
    }
    char c[5];
    readLine("Are You Sure? (y/n): ", c, sizeof(c));
    if (c[0] != 'y' && c[0] != 'Y') {
        info("Cancelled.");
        return;
    }
    for (int i = n - 1; i < count - 1; i++)
        vault[i] = vault[i + 1];
    count--;
    saveVault();
    ok("Entry Deleted.");
}

void changeMaster(void) {
    char oldP[LEN], p1[LEN], p2[LEN];
    readLine("Current master password: ", oldP, LEN);
    if (strcmp(oldP, masterPass) != 0) {
        err("Wrong password!");
        return;
    }
    readLine("New master password    : ", p1, LEN);
    if (strlen(p1) < 4) {
        err("Password Have Atleast 4 Charcter.");
        return;
    }
    readLine("Confirm new password   : ", p2, LEN);
    if (strcmp(p1, p2) != 0) {
        err("Password Not Match.");
        return;
    }
    strcpy(masterPass, p1);
    saveVault();                                  
    ok("Master Password Successfully Changed.");
}


void showMenu(void) {
    printf("\n" CYAN "  ================ Main MENU ================" RESET "\n");
    printf(GREEN   "   1." WHITE " Add entry\n");
    printf(GREEN   "   2." WHITE " View all \n");
    printf(GREEN   "   3." WHITE " Search entry\n");
    printf(YELLOW  "   4." WHITE " Reveal password\n");
    printf(RED     "   5." WHITE " Delete entry\n");
    printf(MAGENTA "   6." WHITE " Change master password\n");
    printf(RED     "   7." WHITE " Save & Exit\n" RESET);
    printf(CYAN "  ======================================" RESET "\n");
}

/* ---------- API MODE (server.js isi ko chalata hai) ---------- */

static void jstr(const char *s) {
    putchar('"');
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') { putchar('\\'); putchar(c); }
        else if (c == '\n') fputs("\\n", stdout);
        else if (c == '\r') fputs("\\r", stdout);
        else if (c == '\t') fputs("\\t", stdout);
        else if (c < 0x20) printf("\\u%04x", c);
        else putchar(c);
    }
    putchar('"');
}

static void apiFail(const char *code) { printf("{\"ok\":false,\"error\":\"%s\"}\n", code); }
static void apiOk(void) { printf("{\"ok\":true}\n"); }

static void apiLine(char *buf, int size) {
    if (!fgets(buf, size, stdin)) { buf[0] = '\0'; return; }
    size_t n = strlen(buf);
    while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r')) buf[--n] = '\0';
}

static int vaultExists(void) {
    FILE *f = fopen(FILE_NAME, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

static int strength(const char *p) {
    int s = 0, lo = 0, up = 0, dg = 0, sy = 0, len = (int)strlen(p);
    for (int i = 0; i < len; i++) {
        unsigned char c = (unsigned char)p[i];
        if (c >= 'a' && c <= 'z') lo = 1;
        else if (c >= 'A' && c <= 'Z') up = 1;
        else if (c >= '0' && c <= '9') dg = 1;
        else sy = 1;
    }
    if (len >= 8) s++;
    if (len >= 12) s++;
    if (lo && up) s++;
    if (dg) s++;
    if (sy) s++;
    s--;
    if (s < 0) s = 0;
    if (s > 4) s = 4;
    return s;
}

static int apiAuth(void) {
    char pw[256];
    apiLine(pw, sizeof pw);
    if (!vaultExists()) { apiFail("no_vault"); return 0; }
    if (strlen(pw) >= LEN || !loadVault(pw)) { apiFail("wrong_password"); return 0; }
    strcpy(masterPass, pw);
    return 1;
}

static int apiEntryFromStdin(Entry *e) {
    char a[256], b[256], c[256];
    apiLine(a, sizeof a);
    apiLine(b, sizeof b);
    apiLine(c, sizeof c);
    if (strlen(a) == 0 || strlen(a) >= LEN || strlen(b) >= LEN ||
        strlen(c) == 0 || strlen(c) >= LEN) {
        apiFail("bad_input");
        return 0;
    }
    strcpy(e->title, a);
    strcpy(e->username, b);
    strcpy(e->password, c);
    return 1;
}

int apiMain(int argc, char **argv) {
    apiMode = 1;
    const char *cmd = argc > 2 ? argv[2] : "";
    int id = argc > 3 ? atoi(argv[3]) : -1;
    char a[256];

    if (strcmp(cmd, "status") == 0) {
        printf("{\"ok\":true,\"exists\":%s}\n", vaultExists() ? "true" : "false");
        return 0;
    }
    if (strcmp(cmd, "init") == 0) {
        apiLine(a, sizeof a);
        if (vaultExists()) { apiFail("exists"); return 0; }
        if (strlen(a) < 4 || strlen(a) >= LEN) { apiFail("bad_password"); return 0; }
        strcpy(masterPass, a);
        count = 0;
        if (!saveVault()) { apiFail("save_failed"); return 0; }
        apiOk();
        return 0;
    }

    if (!apiAuth()) return 0;

    if (strcmp(cmd, "check") == 0) {
        apiOk();
    } else if (strcmp(cmd, "list") == 0) {
        printf("{\"ok\":true,\"entries\":[");
        for (int i = 0; i < count; i++) {
            if (i) putchar(',');
            printf("{\"id\":%d,\"title\":", i);
            jstr(vault[i].title);
            printf(",\"username\":");
            jstr(vault[i].username);
            printf(",\"strength\":%d}", strength(vault[i].password));
        }
        printf("]}\n");
    } else if (strcmp(cmd, "get") == 0) {
        if (id < 0 || id >= count) { apiFail("not_found"); return 0; }
        printf("{\"ok\":true,\"password\":");
        jstr(vault[id].password);
        printf("}\n");
    } else if (strcmp(cmd, "add") == 0) {
        Entry e;
        if (count >= MAX_ENTRIES) { apiFail("full"); return 0; }
        if (!apiEntryFromStdin(&e)) return 0;
        vault[count++] = e;
        if (!saveVault()) { apiFail("save_failed"); return 0; }
        apiOk();
    } else if (strcmp(cmd, "update") == 0) {
        Entry e;
        if (id < 0 || id >= count) { apiFail("not_found"); return 0; }
        if (!apiEntryFromStdin(&e)) return 0;
        vault[id] = e;
        if (!saveVault()) { apiFail("save_failed"); return 0; }
        apiOk();
    } else if (strcmp(cmd, "delete") == 0) {
        if (id < 0 || id >= count) { apiFail("not_found"); return 0; }
        for (int i = id; i < count - 1; i++) vault[i] = vault[i + 1];
        count--;
        if (!saveVault()) { apiFail("save_failed"); return 0; }
        apiOk();
    } else if (strcmp(cmd, "changepw") == 0) {
        apiLine(a, sizeof a);
        if (strlen(a) < 4 || strlen(a) >= LEN) { apiFail("bad_password"); return 0; }
        strcpy(masterPass, a);
        if (!saveVault()) { apiFail("save_failed"); return 0; }
        apiOk();
    } else if (strcmp(cmd, "wipe") == 0) {
        remove(FILE_NAME);
        apiOk();
    } else {
        apiFail("unknown_command");
    }
    return 0;
}

int main(int argc, char **argv) {
    if (argc > 1 && strcmp(argv[1], "--api") == 0) return apiMain(argc, argv);
    enableColors();
    banner();
    if (!login()) return 1;

    int choice;
    do {
        showMenu();
        choice = readInt("Choice: ");
        switch (choice) {
            case 1: addEntry();       break;
            case 2: listEntries();    break;
            case 3: searchEntry();    break;
            case 4: revealPassword(); break;
            case 5: deleteEntry();    break;
            case 6: changeMaster();   break;
            case 7: saveVault(); ok("Vault saved. Thank You!"); break;
            default: err("Invalid choice!");
        }
    } while (choice != 7);

    memset(masterPass, 0, sizeof(masterPass));    
    return 0;
}

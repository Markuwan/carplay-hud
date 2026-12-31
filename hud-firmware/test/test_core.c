// Host tests for components/hudcore. Expected HUD packets were computed with a
// separate Python script straight from the protocol rules in wyhud.h.
#include <stdio.h>
#include <string.h>

#include "ancs.h"
#include "ancs_batch.h"
#include "hudalert.h"
#include "hudrec.h"
#include "hudcmd.h"
#include "hudlang.h"
#include "hudnav.h"
#include "hudroute.h"
#include "hudtext.h"
#include "wyhud.h"

#ifdef CONFIG_HUD_GERMAN
#define EXIT2 "Kreisel 2. Ausf."
#else
#define EXIT2 "Roundabout exit 2"
#endif

static int failures;

#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);        \
            failures++;                                                   \
        }                                                                 \
    } while (0)

static void check_packet(size_t len, const char *buf, const char *want)
{
    if (len != strlen(want) || memcmp(buf, want, len) != 0) {
        printf("FAIL packet: got '%.*s', want '%s'\n", (int)len, buf, want);
        failures++;
    }
}

static void test_wyhud(void)
{
    char b[WYHUD_PACKET_MAX];
    check_packet(wyhud_turn(WYHUD_ICON_RIGHT, 250, 0, b, sizeof(b)), b, "^MTABagcBAAMA+gEAAAAD$");
    check_packet(wyhud_turn(WYHUD_ICON_STRAIGHT, 70000, WYHUD_ICON_LEFT, b, sizeof(b)), b,
                 "^MTAA9wcBAAkRcAEAAQAC$");
    check_packet(wyhud_trip(3599, 12345, b, sizeof(b)), b, "^MTAA7QcJAQAAew==$");
    check_packet(wyhud_trip(10000000, 100000000, b, sizeof(b)), b, "^MTADqQcJ/zv//w==$");
    check_packet(wyhud_text("  Hauptstrasse  ", b, sizeof(b)), b, "^MTAFgQcGDEhhdXB0c3RyYXNzZQ==$");
    check_packet(wyhud_text("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123", b, sizeof(b)), b,
                 "^MTAGVAcGFEFCQ0RFRkdISUpLTE1OT1BRUlNU$");
    check_packet(wyhud_camera(300, b, sizeof(b)), b, "^MTAAmQcDAQEs$");
    check_packet(wyhud_camera(0, b, sizeof(b)), b, "^MTAAawcDAAAA$");
    const uint8_t lanes[] = {WYHUD_LANE_LEFT, WYHUD_LANE_RIGHT | WYHUD_LANE_RECOMMENDED,
                             WYHUD_LANE_STRAIGHT};
    check_packet(wyhud_lanes(lanes, 3, b, sizeof(b)), b, "^MTABdwcEAYMADw8PDw8PDw8P$");

    CHECK(wyhud_text("   ", b, sizeof(b)) == 0);
    CHECK(wyhud_lanes(lanes, 0, b, sizeof(b)) == 0);
    CHECK(wyhud_turn(WYHUD_ICON_RIGHT, 250, 0, b, 10) == 0);  // too small: no partial packet
}

static void check_text(const char *in, const char *want)
{
    char out[64];
    hudtext_ascii(in, out, sizeof(out));
    if (strcmp(out, want) != 0) {
        printf("FAIL text: '%s' -> '%s', want '%s'\n", in, out, want);
        failures++;
    }
}

static void test_hudtext(void)
{
    check_text("Hauptstra\xc3\x9f" "e", "Hauptstrasse");
    check_text("M\xc3\xbcller \xc3\x84rger \xc3\xb6l", "Mueller Aerger oel");
    check_text("\xc5\x81\xc3\xb3" "d\xc5\xba ul. \xc5\x9bw. \xc5\xbb" "eromskiego",
               "Lodz ul. sw. Zeromskiego");
    check_text("\xe2\x81\xa8" "Anna" "\xe2\x81\xa9", "Anna");            // iOS name isolates
    check_text("Hi \xf0\x9f\x98\x80!", "Hi !");                          // emoji dropped
    check_text("\xe2\x80\x9eQuote\xe2\x80\x9c \xe2\x80\x93 ok\xe2\x80\xa6", "\"Quote\" - ok...");
    check_text("line1\nline2", "line1 line2");
    check_text("\xe4\xb8\xad", "?");                                     // unknown letter
    check_text("cut \xc3", "cut ");                                     // truncated sequence

    char small[5];
    CHECK(hudtext_ascii("Strasse", small, sizeof(small)) == 4 && strcmp(small, "Stra") == 0);
    CHECK(hudtext_ascii("\xc3\x9f\xc3\x9f\xc3\x9f", small, sizeof(small)) == 4);  // "ssss", no half "ss"
}

// Builds a Data Source answer: cmd 0, uid, then the attributes.
static size_t answer(uint8_t *b, uint32_t uid, const char *app, const char *title, const char *msg)
{
    size_t n = 0;
    b[n++] = 0;
    b[n++] = (uint8_t)uid; b[n++] = (uint8_t)(uid >> 8);
    b[n++] = (uint8_t)(uid >> 16); b[n++] = (uint8_t)(uid >> 24);
    const char *v[3] = {app, title, msg};
    const uint8_t ids[3] = {0, 1, 3};
    for (int i = 0; i < 3; i++) {
        size_t l = strlen(v[i]);
        b[n++] = ids[i]; b[n++] = (uint8_t)l; b[n++] = (uint8_t)(l >> 8);
        memcpy(&b[n], v[i], l); n += l;
    }
    return n;
}

static void test_ancs(void)
{
    struct ancs_source src;
    const uint8_t ns[8] = {0, 0x12, 1, 3, 0x78, 0x56, 0x34, 0x12};
    CHECK(ancs_parse_source(ns, 8, &src) == 0);
    CHECK(src.event == ANCS_EVENT_ADDED && src.flags == 0x12 && src.category == ANCS_CAT_INCOMING_CALL);
    CHECK(src.count == 3 && src.uid == 0x12345678);
    CHECK(ancs_parse_source(ns, 7, &src) == -1);

    uint8_t req[32];
    const uint8_t want_req[] = {0, 0x78, 0x56, 0x34, 0x12, 0, 1, ANCS_TITLE_MAX, 0, 3,
                                ANCS_MESSAGE_MAX, 0};
    CHECK(ancs_attr_request(0x12345678, req, sizeof(req)) == sizeof(want_req));
    CHECK(memcmp(req, want_req, sizeof(want_req)) == 0);
    CHECK(ancs_attr_request(1, req, 4) == 0);

    uint8_t b[512];
    struct ancs_notif nt;
    size_t n = answer(b, 0x12345678, "de.example.blitzer", "Blitzer 300 m", "Limit 50");
    // Every cut before the end must say "more", the whole answer "done".
    for (size_t cut = 0; cut < n; cut++) CHECK(ancs_parse_attrs(b, cut, &nt) == ANCS_PARSE_MORE);
    CHECK(ancs_parse_attrs(b, n, &nt) == ANCS_PARSE_DONE);
    CHECK(nt.uid == 0x12345678);
    CHECK(strcmp(nt.app_id, "de.example.blitzer") == 0);
    CHECK(strcmp(nt.title, "Blitzer 300 m") == 0 && strcmp(nt.message, "Limit 50") == 0);

    b[0] = 1;  // App Attributes answer: not ours
    CHECK(ancs_parse_attrs(b, n, &nt) == ANCS_PARSE_ERROR);

    CHECK(strcmp(ancs_category_name(ANCS_CAT_SOCIAL), "Social") == 0);
    CHECK(strcmp(ancs_category_name(200), "Unknown") == 0);
}

static void check_alert(uint8_t cat, const char *app, const char *title, const char *msg,
                        const char *want)
{
    struct ancs_notif nt = {0};
    snprintf(nt.app_id, sizeof(nt.app_id), "%s", app);
    snprintf(nt.title, sizeof(nt.title), "%s", title);
    snprintf(nt.message, sizeof(nt.message), "%s", msg);
    char out[128] = "";
    int shown = hudalert_text(cat, &nt, out, sizeof(out));
    if (want ? (!shown || strcmp(out, want) != 0) : shown) {
        printf("FAIL alert %s/%s: shown=%d '%s', want '%s'\n", app, title, shown, out,
               want ? want : "(not shown)");
        failures++;
    }
}

static uint32_t camera_m(const char *app, const char *title, const char *msg)
{
    struct ancs_notif nt = {0};
    snprintf(nt.app_id, sizeof(nt.app_id), "%s", app);
    snprintf(nt.title, sizeof(nt.title), "%s", title);
    snprintf(nt.message, sizeof(nt.message), "%s", msg);
    return hudalert_camera_m(&nt);
}

#define BLITZER "com.eifrig.blitzerdepro"
#define BUL " \xe2\x80\xa2 "  // " • " as Blitzer.de PRO writes it

#ifdef CONFIG_HUD_CAMERA_WARNINGS
static void test_blitzer(void)
{
    // Real warnings, 2026-12-08 (simulated drive past a fixed camera).
    const char *real[] = {"Fester Blitzer" BUL "50 km/h" BUL "450 Meter",
                          "Fester Blitzer" BUL "50 km/h" BUL "250 Meter",
                          "Fester Blitzer" BUL "50 km/h" BUL "50 Meter"};
    const uint32_t want_m[] = {450, 250, 50};
    for (int i = 0; i < 3; i++) {
        check_alert(ANCS_CAT_LOCATION, BLITZER, "Blitzer.de PRO", real[i], "Blitzer 50 km/h");
        CHECK(camera_m(BLITZER, "Blitzer.de PRO", real[i]) == want_m[i]);
    }
    // Guesses for forms not seen yet.
    CHECK(camera_m(BLITZER, "Blitzer.de PRO", "Mobiler Blitzer" BUL "1,2 km") == 1200);
    CHECK(camera_m(BLITZER, "Blitzer.de PRO", "Blitzer" BUL "1.200 Meter") == 1200);
    CHECK(camera_m(BLITZER, "Blitzer.de PRO", "Blitzer" BUL "80 m") == 80);
    CHECK(camera_m(BLITZER, "Blitzer.de PRO", "Blitzer" BUL "0 Meter") == 1);  // 0 would clear it
    CHECK(camera_m(BLITZER, "Blitzer.de PRO", "Blitzer" BUL "50 km/h") == 0);
    CHECK(camera_m(BLITZER, "Blitzer.de PRO", "Stauende") == 0);
    CHECK(camera_m(BLITZER, "Blitzer in 300 m", "") == 0);
    CHECK(camera_m("io.robbie.HomeAssistant", "x", "Blitzer" BUL "450 Meter") == 0);
    check_alert(ANCS_CAT_LOCATION, BLITZER, "Blitzer.de PRO", "Mobiler Blitzer" BUL "1,2 km",
                "Mobil");
    check_alert(ANCS_CAT_LOCATION, BLITZER, "Blitzer.de PRO",
                "Mobiler Blitzer" BUL "70 km/h" BUL "300 Meter", "Mobil 70 km/h");
    check_alert(ANCS_CAT_LOCATION, BLITZER, "Blitzer.de PRO", "Fester Blitzerturm" BUL "80 m",
                "Fester Blitzerturm");
    // A camera in a trailer. With a three-digit speed it is exactly the 20 characters of the HUD.
    const char *trailer[] = {"Blitzer-Anh\xc3\xa4nger", "Blitzer Anh\xc3\xa4nger", "Blitzeranh\xc3\xa4nger",
                             "Blitzer-Anha\xcc\x88nger"};
    for (int i = 0; i < 4; i++) {
        char m[100];
        snprintf(m, sizeof(m), "%s" BUL "50 km/h" BUL "150 Meter", trailer[i]);
        check_alert(ANCS_CAT_LOCATION, BLITZER, "Blitzer.de PRO", m, "Blitzer-Anh 50 km/h");
        CHECK(camera_m(BLITZER, "Blitzer.de PRO", m) == 150);
    }
    check_alert(ANCS_CAT_LOCATION, BLITZER, "Blitzer.de PRO",
                "Blitzer-Anh\xc3\xa4nger" BUL "100 km/h" BUL "150 Meter", "Blitzer-Anh 100 km/h");
    check_alert(ANCS_CAT_LOCATION, BLITZER, "Blitzer.de PRO",
                "Blitzer-Anh\xc3\xa4nger" BUL "150 Meter", "Blitzer-Anh");
    check_alert(ANCS_CAT_LOCATION, BLITZER, "Blitzer.de PRO",
                "Blitzer-Anh\xc3\xa4nger" BUL "50 km/h", "! Blitzer-Anh 50 km/h");
    check_alert(ANCS_CAT_LOCATION, BLITZER, "Blitzer.de PRO",
                "Anh\xc3\xa4nger auf der Fahrbahn" BUL "300 Meter", "Anhaenger auf der Fahrbahn");
    CHECK(strlen("Blitzer-Anh 100 km/h") == WYHUD_TEXT_MAX);
    // A jam keeps the camera symbol and its distance.
    check_alert(ANCS_CAT_LOCATION, BLITZER, "Blitzer.de PRO", "Stau" BUL "1,0 km", "Stau");
    CHECK(camera_m(BLITZER, "Blitzer.de PRO", "Stau" BUL "1,0 km") == 1000);
    check_alert(ANCS_CAT_LOCATION, BLITZER, "Blitzer.de PRO", "Stauende", "! Stauende");
    check_alert(ANCS_CAT_LOCATION, BLITZER, "Blitzer.de PRO", "Gefahr" BUL "Stau", "! Gefahr Stau");

    struct ancs_notif nt = {0};
    snprintf(nt.app_id, sizeof(nt.app_id), BLITZER);
    CHECK(hudalert_show_ms(ANCS_CAT_LOCATION, &nt) == 120000);
    // With a distance: gone after a while even if the iPhone never removes it.
    const struct { const char *msg; uint32_t ms; } show[] = {
        {"Fester Blitzer" BUL "50 km/h" BUL "150 Meter", 23750},
        {"Fester Blitzer" BUL "50 km/h" BUL "50 Meter", 11250},
        {"Fester Blitzer" BUL "50 km/h" BUL "450 Meter", 61250},
        {"Mobiler Blitzer" BUL "2 km", 120000},
        {"Mobiler Blitzer" BUL "99999 km", 120000},
        {"Stauende", 120000}};
    for (size_t i = 0; i < sizeof(show) / sizeof(show[0]); i++) {
        snprintf(nt.message, sizeof(nt.message), "%s", show[i].msg);
        CHECK(hudalert_show_ms(ANCS_CAT_LOCATION, &nt) == show[i].ms);
    }
    check_alert(ANCS_CAT_OTHER, "de.Example.BLITZER.pro", "Blitzer in 300 m", "", "! Blitzer in 300 m");
    check_alert(ANCS_CAT_LOCATION, "de.example.blitzer", "", "Mobile control", "! Mobile control");
    check_alert(ANCS_CAT_LOCATION, BLITZER, "App aktiv", "", NULL);
    check_alert(ANCS_CAT_LOCATION, BLITZER, "app AKTIV", "", NULL);
    check_alert(ANCS_CAT_LOCATION, BLITZER, "App aktiviert Blitzer", "", "! App aktiviert Blitzer");
}
#else
// The default: nothing at all from these apps, whatever the category.
static void test_blitzer(void)
{
    const char *msg = "Fester Blitzer" BUL "50 km/h" BUL "450 Meter";
    for (int category = 0; category < 12; category++)
        check_alert((uint8_t)category, BLITZER, "Blitzer.de PRO", msg, NULL);
    CHECK(camera_m(BLITZER, "Blitzer.de PRO", msg) == 0);
}
#endif

// A command must give the same packet as calling the builder directly.
static void check_cmd(const char *line, int slot, size_t want_len, const char *want)
{
    struct hudcmd c;
    if (hudcmd_parse(line, &c) != HUDCMD_FRAME || c.slot != slot || c.len != want_len ||
        memcmp(c.pkt, want, want_len) != 0) {
        printf("FAIL cmd '%s': kind %d slot %d len %zu\n", line, c.kind, c.slot, c.len);
        failures++;
    }
}

static void test_hudcmd(void)
{
    char w[WYHUD_PACKET_MAX];
    struct hudcmd c;

    check_cmd("turn 2 250", HUDCMD_SLOT_TURN, wyhud_turn(2, 250, 0, w, sizeof(w)), w);
    check_cmd("  turn 11 1200 3 ", HUDCMD_SLOT_TURN, wyhud_turn(11, 1200, 3, w, sizeof(w)), w);
    check_cmd("trip 600 8000", HUDCMD_SLOT_TRIP, wyhud_trip(600, 8000, w, sizeof(w)), w);
    check_cmd("cam 300", HUDCMD_SLOT_CAMERA, wyhud_camera(300, w, sizeof(w)), w);
    check_cmd("cam 0", HUDCMD_SLOT_CAMERA, wyhud_camera(0, w, sizeof(w)), w);
    check_cmd("text Hallo Welt", HUDCMD_SLOT_TEXT, wyhud_text("Hallo Welt", w, sizeof(w)), w);
    check_cmd("text Stra\xc3\x9f" "e \xc5\x81\xc3\xb3" "d\xc5\xba", HUDCMD_SLOT_TEXT,
              wyhud_text("Strasse Lodz", w, sizeof(w)), w);
    const uint8_t l[] = {WYHUD_LANE_LEFT | WYHUD_LANE_RECOMMENDED, WYHUD_LANE_STRAIGHT,
                         WYHUD_LANE_SLIGHT_RIGHT, WYHUD_LANE_UTURN, 7};
    check_cmd("lanes L* S SR U 7", HUDCMD_SLOT_LANES, wyhud_lanes(l, 5, w, sizeof(w)), w);

    CHECK(hudcmd_parse("demo off", &c) == HUDCMD_DEMO_OFF);
    CHECK(hudcmd_parse("demo on", &c) == HUDCMD_DEMO_ON);
    CHECK(hudcmd_parse("help", &c) == HUDCMD_HELP);
    CHECK(hudcmd_parse("record", &c) == HUDCMD_RECORD);
    CHECK(hudcmd_parse("blitzer Fester Blitzer 50 km/h", &c) == HUDCMD_BLITZER &&
          strcmp(c.arg, "Fester Blitzer 50 km/h") == 0);
    CHECK(hudcmd_parse("blitzer", &c) == HUDCMD_BLITZER && c.arg[0] == 0);

    const char *bad[] = {"", "turn", "turn 2", "turn x 250", "turn 2 250m", "turn 2 250 3 4",
                         "turn 70000 5", "cam", "cam -1", "trip 5", "text", "lanes",
                         "lanes Q", "lanes 16", "lanes S S S S S S S S S S S S S",
                         "demo", "demo maybe", "demo on now", "help me", "turnx 2 5", "foo"};
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        if (hudcmd_parse(bad[i], &c) != HUDCMD_ERROR) {
            printf("FAIL cmd '%s' should be an error\n", bad[i]);
            failures++;
        }
    }

    CHECK(hudcmd_parse("route", &c) == HUDCMD_ROUTE);
    CHECK(hudcmd_parse("route x", &c) == HUDCMD_ERROR);
    CHECK(hudcmd_parse("wifi TestNet geheim 123", &c) == HUDCMD_WIFI);
    CHECK(!strcmp(c.name, "TestNet") && !strcmp(c.password, "geheim 123"));
    CHECK(hudcmd_parse("wifi TestNet kurz", &c) == HUDCMD_ERROR);
    CHECK(hudcmd_parse("wifi TestNet", &c) == HUDCMD_ERROR);
    CHECK(hudcmd_parse("wifi 123456789012345678901234567890123 12345678", &c) == HUDCMD_ERROR);
    CHECK(hudcmd_parse("wifi A 1234567890123456789012345678901234567890123456789012345678901234", &c) ==
          HUDCMD_ERROR);
}

static void test_hudalert(void)
{
    check_alert(ANCS_CAT_INCOMING_CALL, "com.apple.mobilephone", "\xe2\x81\xa8J\xc3\xbcrgen\xe2\x81\xa9",
                "", "CALL Juergen");
    check_alert(ANCS_CAT_SOCIAL, "net.whatsapp.WhatsApp", "Anna", "Bin gleich da", "MSG Anna");
    check_alert(ANCS_CAT_OTHER, "io.robbie.HomeAssistant", "!! Wasser !!", "Wasser L\xc3\xa4uft Aus",
                "!! Wasser !!");
    check_alert(ANCS_CAT_OTHER, "io.robbie.HomeAssistant", "", "Wasser L\xc3\xa4uft Aus",
                "Wasser Laeuft Aus");
    check_alert(ANCS_CAT_EMAIL, "com.apple.mobilemail", "Boss", "Hi", NULL);
    check_alert(ANCS_CAT_MISSED_CALL, "com.apple.mobilephone", "Anna", "", NULL);

    struct ancs_notif nt = {0};
    snprintf(nt.app_id, sizeof(nt.app_id), "com.apple.mobilephone");
    CHECK(hudalert_show_ms(ANCS_CAT_INCOMING_CALL, &nt) == 120000);
    CHECK(hudalert_show_ms(ANCS_CAT_MISSED_CALL, &nt) == 6000);
    snprintf(nt.app_id, sizeof(nt.app_id), "net.whatsapp.WhatsApp");
    CHECK(hudalert_show_ms(ANCS_CAT_SOCIAL, &nt) == 6000);
}

static void test_batch(void)
{
    struct ancs_batch b = {0};
    struct ancs_batch_item out[ANCS_BATCH_MAX];
    int seen;

    // One or two real notifications: fetched, in order.
    ancs_batch_add(&b, 7, ANCS_CAT_SOCIAL, 0x10);
    ancs_batch_add(&b, 8, ANCS_CAT_OTHER, 0x10);
    CHECK(ancs_batch_settle(&b, out, &seen) == 2 && seen == 2);
    CHECK(out[0].uid == 7 && out[0].category == ANCS_CAT_SOCIAL && out[1].uid == 8);
    CHECK(ancs_batch_settle(&b, out, &seen) == 0 && seen == 0);  // emptied

    // Three in a row: a replay, all dropped.
    for (uint32_t u = 0; u < 3; u++) ancs_batch_add(&b, u, ANCS_CAT_OTHER, 0x10);
    CHECK(ancs_batch_settle(&b, out, &seen) == 0 && seen == 3);

    // A big replay overflows the batch: still dropped, size counted.
    for (uint32_t u = 0; u < 30; u++) ancs_batch_add(&b, u, ANCS_CAT_OTHER, 0x10);
    CHECK(ancs_batch_settle(&b, out, &seen) == 0 && seen == 30);

    // A call removed before the batch settled: nothing to fetch.
    ancs_batch_add(&b, 93, ANCS_CAT_INCOMING_CALL, 0x1a);
    CHECK(ancs_batch_remove(&b, 93));
    CHECK(!ancs_batch_remove(&b, 93));
    CHECK(ancs_batch_settle(&b, out, &seen) == 0 && seen == 1);
}

static void test_hudnav(void)
{
    // Icons, per the table in docs/hud-protocol.md.
    CHECK(hudnav_icon(1, 0) == WYHUD_ICON_LEFT);
    CHECK(hudnav_icon(49, 0) == WYHUD_ICON_STRAIGHT);
    CHECK(hudnav_icon(52, 0) == WYHUD_ICON_LEFT);
    CHECK(hudnav_icon(2, 0) == WYHUD_ICON_RIGHT);
    CHECK(hudnav_icon(21, 0) == WYHUD_ICON_RIGHT);
    CHECK(hudnav_icon(50, 0) == WYHUD_ICON_SLIGHT_RIGHT);
    CHECK(hudnav_icon(23, 0) == WYHUD_ICON_KEEP_RIGHT);
    CHECK(hudnav_icon(8, 0) == WYHUD_ICON_KEEP_RIGHT);
    CHECK(hudnav_icon(9, 0) == WYHUD_ICON_MERGE);
    CHECK(hudnav_icon(47, 0) == WYHUD_ICON_SHARP_LEFT);
    CHECK(hudnav_icon(48, 0) == WYHUD_ICON_SHARP_RIGHT);
    CHECK(hudnav_icon(4, 0) == WYHUD_ICON_UTURN_LEFT);
    CHECK(hudnav_icon(26, 1) == WYHUD_ICON_UTURN_RIGHT);
    CHECK(hudnav_icon(12, 0) == WYHUD_ICON_ARRIVE);
    CHECK(hudnav_icon(24, 0) == WYHUD_ICON_ARRIVE);
    CHECK(hudnav_icon(13, 0) == WYHUD_ICON_LEFT);
    CHECK(hudnav_icon(14, 0) == WYHUD_ICON_KEEP_RIGHT);
    CHECK(hudnav_icon(5, 0) == WYHUD_ICON_STRAIGHT);
    CHECK(hudnav_icon(29, 0) == WYHUD_ICON_STRAIGHT);
    CHECK(hudnav_icon(15, 0) == WYHUD_ICON_STRAIGHT);
    CHECK(hudnav_icon(HUDNAV_NONE_U8, 0) == WYHUD_ICON_STRAIGHT);

    CHECK(hudnav_roundabout_exit(28) == 1);
    CHECK(hudnav_roundabout_exit(29) == 2);
    CHECK(hudnav_roundabout_exit(46) == 19);
    CHECK(hudnav_roundabout_exit(6) == 0);
    CHECK(hudnav_roundabout_exit(47) == 0);

    // Lanes: left (-90), straight preferred (0), slight right good (+44), U-turn (-180),
    // no angle, sharp right (+136).
    struct hudnav_lane l[6];
    l[0] = (struct hudnav_lane){HUDNAV_LANE_NOT_GOOD, -45};
    l[1] = (struct hudnav_lane){HUDNAV_LANE_PREFERRED, 0};
    l[2] = (struct hudnav_lane){HUDNAV_LANE_GOOD, 22};
    l[3] = (struct hudnav_lane){HUDNAV_LANE_NOT_GOOD, -90};
    l[4] = (struct hudnav_lane){HUDNAV_LANE_NOT_GOOD, HUDNAV_NO_ANGLE};
    l[5] = (struct hudnav_lane){HUDNAV_LANE_NOT_GOOD, 68};
    uint8_t k[HUDNAV_MAX_LANES];
    CHECK(hudnav_lane_kinds(l, 6, k, sizeof(k)) == 6);
    CHECK(k[0] == WYHUD_LANE_LEFT);
    CHECK(k[1] == (WYHUD_LANE_STRAIGHT | WYHUD_LANE_RECOMMENDED));
    CHECK(k[2] == WYHUD_LANE_SLIGHT_RIGHT);  // good, but a preferred lane exists
    CHECK(k[3] == WYHUD_LANE_UTURN);
    CHECK(k[4] == WYHUD_LANE_STRAIGHT);
    CHECK(k[5] == WYHUD_LANE_RIGHT);

    // No preferred lane: the good ones are recommended.
    l[1].status = HUDNAV_LANE_NOT_GOOD;
    CHECK(hudnav_lane_kinds(l, 6, k, sizeof(k)) == 6);
    CHECK(k[1] == WYHUD_LANE_STRAIGHT);
    CHECK(k[2] == (WYHUD_LANE_SLIGHT_RIGHT | WYHUD_LANE_RECOMMENDED));

    CHECK(hudnav_lane_kinds(l, 6, k, 2) == 2);
    CHECK(hudnav_lane_kinds(l, 0, k, sizeof(k)) == 0);
}

// ---- route guidance, made-up messages ----

struct buf { uint8_t b[600]; size_t n; };

static void add(struct buf *m, uint16_t id, const void *v, size_t n)
{
    uint8_t h[4] = {(uint8_t)((n + 4) >> 8), (uint8_t)(n + 4), (uint8_t)(id >> 8), (uint8_t)id};
    memcpy(m->b + m->n, h, 4);
    memcpy(m->b + m->n + 4, v, n);
    m->n += n + 4;
}
static void add_num(struct buf *m, uint16_t id, uint32_t v, size_t n)
{
    uint8_t b[8] = {0};
    for (size_t i = 0; i < n && i < 4; i++) b[n - 1 - i] = (uint8_t)(v >> (8 * i));
    add(m, id, b, n);
}
static void add_str(struct buf *m, uint16_t id, const char *t) { add(m, id, t, strlen(t) + 1); }
static struct buf msg(uint16_t id)
{
    return (struct buf){.b = {0x40, 0x40, 0, 0, (uint8_t)(id >> 8), (uint8_t)id}, .n = 6};
}
static void give(struct hudroute *r, struct buf *m, uint32_t now)
{
    m->b[2] = (uint8_t)(m->n >> 8);
    m->b[3] = (uint8_t)m->n;
    hudroute_message(r, m->b, m->n, now);
}
static void give_turn(struct hudroute *r, uint16_t index, uint8_t type, const char *road, uint32_t now)
{
    struct buf m = msg(0x5202);
    add_num(&m, 0, 5001, 2);
    add_num(&m, 1, index, 2);
    add_num(&m, 3, type, 1);
    add_str(&m, 4, road);
    add_num(&m, 8, 0, 1);
    give(r, &m, now);
}
// meters < 0: no distance; second < 0: only one turn in the list
static void give_update(struct hudroute *r, uint8_t state, int turn, int second, int meters, uint32_t now)
{
    struct buf m = msg(0x5201);
    add_num(&m, 0, 5001, 2);
    add_num(&m, 1, state, 1);
    if (state != 0) {
        add_str(&m, 3, "Hauptstra\xc3\x9f" "e");
        add_num(&m, 6, 600, 8);
        add_num(&m, 7, 4300, 4);
        if (meters >= 0) add_num(&m, 10, (uint32_t)meters, 4);
        uint8_t l[4] = {(uint8_t)(turn >> 8), (uint8_t)turn, (uint8_t)(second >> 8), (uint8_t)second};
        if (turn >= 0) add(&m, 13, l, second >= 0 ? 4 : 2);
        add_num(&m, 16, 0, 2);
        add_num(&m, 18, 1, 1);
    }
    give(r, &m, now);
}

static void test_hudroute(void)
{
    static struct hudroute r;
    const struct hudroute_view *v;
    uint32_t t = 0xFFFFF000u;  // the clock wraps during the test

    hudroute_init(&r);
    CHECK(!hudroute_view(&r, t)->active);
    CHECK(!hudroute_view(&r, t + 60000)->active);

    // A normal turn, with the one after it.
    give_turn(&r, 0, 2, "Bahnhofstra\xc3\x9f" "e", t);
    give_turn(&r, 1, 1, "Am Markt", t);
    give_update(&r, 1, 0, 1, 258, t);
    v = hudroute_view(&r, t);
    CHECK(v->active && v->icon == WYHUD_ICON_RIGHT && v->next_icon == WYHUD_ICON_LEFT);
    CHECK(v->meters == 258 && v->trip_s == 600 && v->trip_m == 4300 && v->lane_count == 0);
    CHECK(!strcmp(v->text, "Bahnhofstrasse"));

    // Lanes: left not good, straight/right with right to take.
    struct buf m = msg(0x5204), a = {.n = 0}, b = {.n = 0};
    add_num(&a, 0, 0, 2); add_num(&a, 1, 0, 1); add_num(&a, 2, (uint16_t)-90, 2);
    add_num(&b, 0, 1, 2); add_num(&b, 1, 2, 1); add_num(&b, 2, 0, 2); add_num(&b, 3, 90, 2);
    add_num(&m, 0, 5001, 2); add_num(&m, 1, 0, 2); add(&m, 2, a.b, a.n); add(&m, 2, b.b, b.n);
    give(&r, &m, t);
    v = hudroute_view(&r, t);
    CHECK(v->lane_count == 2 && v->lanes[0] == WYHUD_LANE_LEFT);
    CHECK(v->lanes[1] == (WYHUD_LANE_RIGHT | WYHUD_LANE_RECOMMENDED));

    // A new turn: not shown with the old turn's distance, but at the latest after 300 ms.
    give_update(&r, 1, 1, -1, 0, t += 1000);
    give_update(&r, 1, 1, -1, 0, t);
    v = hudroute_view(&r, t);
    CHECK(v->icon == WYHUD_ICON_LEFT && v->meters == 0);  // distance came along
    give_turn(&r, 2, 29, "Ring", t);
    give_update(&r, 1, 2, -1, 0, t += 1000);
    CHECK(hudroute_view(&r, t + 70)->icon == WYHUD_ICON_LEFT);
    give_update(&r, 1, 2, -1, 500, t + 73);
    v = hudroute_view(&r, t + 73);
    CHECK(v->icon == WYHUD_ICON_STRAIGHT && v->meters == 500 && !strcmp(v->text, EXIT2));
    give_turn(&r, 3, 13, "", t);
    give_update(&r, 1, 3, -1, 500, t += 1000);
    CHECK(!strcmp(hudroute_view(&r, t + 299)->text, EXIT2));
    v = hudroute_view(&r, t + 300);
    CHECK(v->icon == WYHUD_ICON_LEFT);
    CHECK(!strcmp(v->text, TXT_BEAR_LEFT " Hauptstrasse"));  // no road name: the current one

    // Silent app, but the dongle is alive: the turn stays.
    for (int i = 0; i < 24; i++) hudroute_message(&r, NULL, 0, t += 5000);
    CHECK(hudroute_view(&r, t)->active && hudroute_view(&r, t)->meters == 500);

    // Reroute: the last turn stays, then the new one with number 0 again.
    give_update(&r, 5, 3, -1, 500, t);
    give_update(&r, 0, -1, -1, -1, t += 100);
    give_update(&r, 3, -1, -1, -1, t += 10);
    CHECK(hudroute_view(&r, t + 900)->active && hudroute_view(&r, t + 900)->meters == 500);
    give_update(&r, 1, 0, -1, 80, t += 900);
    CHECK(hudroute_view(&r, t)->meters == 500);  // turn 0 of the old route is not used
    give_turn(&r, 0, 48, "Neu", t);
    v = hudroute_view(&r, t);
    CHECK(v->icon == WYHUD_ICON_SHARP_RIGHT && v->meters == 80 && !strcmp(v->text, "Neu"));

    // Route ended: gone after 5 s.
    give_update(&r, 0, -1, -1, -1, t);
    CHECK(hudroute_view(&r, t)->active);
    CHECK(hudroute_view(&r, t + 4900)->active);
    CHECK(!hudroute_view(&r, t + 5000)->active);
    t += 5000;

    // Google Maps before the car moves: a turn, but no distance. Straight, the road as text.
    give_turn(&r, 0, 2, "Zuerst", t);
    give_update(&r, 1, 0, -1, -1, t);
    CHECK(!hudroute_view(&r, t)->active);  // the distance may come at once, so wait a little
    v = hudroute_view(&r, t += 5000);
    CHECK(v->active && v->icon == WYHUD_ICON_STRAIGHT && v->meters == 0 && !strcmp(v->text, "Zuerst"));
    give_update(&r, 1, 0, -1, 300, t);
    CHECK(hudroute_view(&r, t)->icon == WYHUD_ICON_RIGHT);

    // Arrival, shown for 30 s.
    give_update(&r, 2, 0, -1, 0, t += 1000);
    v = hudroute_view(&r, t);
    CHECK(v->active && v->icon == WYHUD_ICON_ARRIVE && !strcmp(v->text, TXT_ARRIVED));
    for (int i = 0; i < 6; i++) hudroute_message(&r, NULL, 0, t += 5000);
    CHECK(hudroute_view(&r, t)->active);
    CHECK(!hudroute_view(&r, t + 1)->active);

    // The iPhone leaves or connects again: old route gone.
    give_update(&r, 1, 0, -1, 300, t);
    CHECK(hudroute_view(&r, t)->active);
    m = msg(0x1D00);
    give(&r, &m, t);
    CHECK(hudroute_view(&r, t)->active && !hudroute_view(&r, t + 5000)->active);

    // Nothing from the dongle for 15 s.
    give_turn(&r, 0, 2, "Weg", t += 5000);
    give_update(&r, 1, 0, -1, 300, t);
    CHECK(hudroute_view(&r, t + 15000)->active);
    CHECK(!hudroute_view(&r, t + 15001)->active);
    CHECK(!hudroute_view(&r, t + 15100)->active);

    // Long routes: old turns make room, big numbers don't overflow.
    t += 20000;
    for (int i = 0; i < 300; i++) give_turn(&r, (uint16_t)i, i == 299 ? 1 : 2, "X", t);
    give_update(&r, 1, 299, -1, 183000, t);
    v = hudroute_view(&r, t);
    CHECK(v->icon == WYHUD_ICON_LEFT && v->meters == 183000);

    // Damaged messages change nothing and don't crash.
    struct hudroute before = r;
    m = msg(0x5201);
    add_num(&m, 1, 0, 1);
    give(&r, &m, t);
    r = before;
    m.b[7] = 200;  // parameter longer than the message
    hudroute_message(&r, m.b, m.n, t);
    hudroute_message(&r, m.b, 3, t);
    m.b[2] = 9;
    hudroute_message(&r, m.b, m.n, t);
    CHECK(!memcmp(&r, &before, sizeof(r)));
    unsigned seed = 1;
    for (int i = 0; i < 200000; i++) {  // random bytes behind a valid header
        struct buf x = msg((uint16_t)(0x5201 + i % 4));
        size_t n = 8 + (seed = seed * 1103515245u + 12345u) / 65536 % 60;
        for (size_t k = 6; k < n; k++) x.b[k] = (uint8_t)((seed = seed * 1103515245u + 12345u) >> 16) % (k % 4 ? 20 : 2);
        x.n = n;
        give(&r, &x, t);
        hudroute_view(&r, t);
    }
}

// Google Maps names no road for the destination.
static void test_hudroute_destination(void)
{
    static struct hudroute r;
    hudroute_init(&r);
    give_turn(&r, 0, 12, "", 1000);
    give_update(&r, 1, 0, -1, 50, 1000);
    r.road[0] = 0;
    const struct hudroute_view *v = hudroute_view(&r, 1000);
    CHECK(v->active && v->icon == WYHUD_ICON_ARRIVE && v->meters == 50 && v->type == 12 && !strcmp(v->text, TXT_DESTINATION));
    give_turn(&r, 0, 12, "Hafenweg", 1100);
    CHECK(!strcmp(hudroute_view(&r, 1100)->text, "Hafenweg"));
    give_turn(&r, 0, 1, "", 1200);
    CHECK(!strcmp(hudroute_view(&r, 1200)->text, ""));  // only beside the flag
}

// The HUD has no slight left, so the text line says it.
static void test_hudroute_hint(void)
{
    static struct hudroute r;
    const struct { uint8_t type; const char *text; } want[] = {
        {49, TXT_BEAR_LEFT " Hafenweg"}, {13, TXT_BEAR_LEFT " Hafenweg"},
        {22, TXT_BEAR_LEFT " Hafenweg"}, {52, TXT_BEAR_LEFT " Hafenweg"},
        {1, "Hafenweg"}, {20, "Hafenweg"}, {47, "Hafenweg"},
        {50, "Hafenweg"}};
    for (size_t i = 0; i < sizeof(want) / sizeof(want[0]); i++) {
        hudroute_init(&r);
        give_turn(&r, 0, want[i].type, "Hafenweg", 1000);
        give_update(&r, 1, 0, -1, 300, 1000);
        CHECK(!strcmp(hudroute_view(&r, 1000)->text, want[i].text));
        if (want[i].type == 49) CHECK(hudroute_view(&r, 1000)->icon == WYHUD_ICON_STRAIGHT && hudroute_view(&r, 1000)->meters == 300);
    }
    // Without a distance no turn is shown, so no hint either.
    hudroute_init(&r);
    give_turn(&r, 0, 49, "Hafenweg", 1000);
    give_update(&r, 1, 0, -1, -1, 1000);
    hudroute_view(&r, 1000);
    CHECK(!strcmp(hudroute_view(&r, 6000)->text, "Hafenweg"));
}

// A board that reconnects after more than 32 turns gets them in the dongle's slot order: the newest
// ones first. The next new turn must not push out the one that is coming up.
static void test_hudroute_reconnect(void)
{
    static struct hudroute r;
    hudroute_init(&r);
    char road[16];
    for (int slot = 0; slot < 32; slot++) {
        int i = slot < 4 ? 32 + slot : slot;
        snprintf(road, sizeof(road), "Weg %d", i);
        give_turn(&r, i, 1, road, 1000);
    }
    give_update(&r, 1, 32, 33, 400, 1000);
    CHECK(!strcmp(hudroute_view(&r, 1000)->text, "Weg 32"));
    give_turn(&r, 36, 2, "Weg 36", 2000);
    give_turn(&r, 37, 2, "Weg 37", 2000);
    give_update(&r, 1, 32, 33, 300, 2000);
    CHECK(!strcmp(hudroute_view(&r, 2000)->text, "Weg 32") && hudroute_view(&r, 2000)->meters == 300);
    give_update(&r, 1, 37, -1, 200, 3000);
    hudroute_view(&r, 3000);
    CHECK(!strcmp(hudroute_view(&r, 3500)->text, "Weg 37"));
}

static void test_hudframes(void)
{
    static struct hudframes_sender s;
    struct hudframes f;
    struct hudroute_view v = {0};
    uint32_t t = 1000;
    hudframes_connected(&s, t);
    hudroute_frames(&v, &f);
    CHECK(hudframes_due(&s, &f, 0, t) == 0);  // no route at the start: nothing is sent

    v = (struct hudroute_view){.active = true, .icon = WYHUD_ICON_LEFT, .meters = 300, .trip_s = 60,
                               .trip_m = 900, .text = "Weg"};
    hudroute_frames(&v, &f);
    unsigned due = hudframes_due(&s, &f, HUDFRAMES_ALL, t += 100);
    CHECK(due == (1u << HUDCMD_SLOT_TURN | 1u << HUDCMD_SLOT_TRIP | 1u << HUDCMD_SLOT_TEXT));
    for (int i = 0; i < HUDCMD_SLOTS; i++)
        if (due >> i & 1) hudframes_sent(&s, &f, i);
    CHECK(hudframes_due(&s, &f, HUDFRAMES_ALL, t += 100) == 0);
    v.meters = 200;
    hudroute_frames(&v, &f);
    CHECK(hudframes_due(&s, &f, HUDFRAMES_ALL, t += 100) == 1u << HUDCMD_SLOT_TURN);
    CHECK(hudframes_due(&s, &f, HUDFRAMES_ALL, t += 100) == 1u << HUDCMD_SLOT_TURN);  // not sent: again
    hudframes_sent(&s, &f, HUDCMD_SLOT_TURN);
    CHECK(hudframes_due(&s, &f, HUDFRAMES_ALL, t += 2000) == HUDFRAMES_ALL);  // refresh
    CHECK(hudframes_due(&s, &f, HUDFRAMES_ALL, t += 100) == 0);

    v.text[0] = 0;  // an empty text still replaces the old one
    hudroute_frames(&v, &f);
    CHECK(hudframes_due(&s, &f, 0, t) == 1u << HUDCMD_SLOT_TEXT);
    v.active = false;  // the old turn is replaced once, then silence
    hudroute_frames(&v, &f);
    due = hudframes_due(&s, &f, 0, t);
    CHECK(due == (1u << HUDCMD_SLOT_TURN | 1u << HUDCMD_SLOT_TRIP | 1u << HUDCMD_SLOT_TEXT));
}

// ---- recorder, on flash in RAM: writing can only clear bits ----

static uint8_t rec_mem[3 * HUDREC_SECTOR];
static char rec_out[sizeof(rec_mem) + 1];
static size_t rec_len;

static int rec_read(size_t off, void *to, size_t n)
{
    memcpy(to, rec_mem + off, n);
    return 0;
}

static int rec_write(size_t off, const void *from, size_t n)
{
    CHECK(off + n <= sizeof(rec_mem));
    for (size_t i = 0; i < n; i++) rec_mem[off + i] &= ((const uint8_t *)from)[i];
    return 0;
}

static int rec_erase(size_t off)
{
    memset(rec_mem + off, 0xFF, HUDREC_SECTOR);
    return 0;
}

static void rec_take(const char *text, size_t n)
{
    memcpy(rec_out + rec_len, text, n);
    rec_len += n;
    rec_out[rec_len] = 0;
}

static const char *rec_dump(const struct hudrec *r)
{
    rec_len = 0;
    rec_out[0] = 0;
    hudrec_dump(r, rec_take);
    return rec_out;
}

static void test_hudrec(void)
{
    static const struct hudrec_flash flash = {3, rec_read, rec_write, rec_erase};
    struct hudrec r;
    memset(rec_mem, 0x5A, sizeof(rec_mem));  // what another firmware left there
    hudrec_open(&r, &flash);
    CHECK(strcmp(rec_dump(&r), "") == 0);
    CHECK(hudrec_add(&r, "one") == 0 && hudrec_add(&r, "z\xc3\xb6lf") == 0);
    hudrec_open(&r, &flash);  // after a restart
    CHECK(strcmp(rec_dump(&r), "\none\nz\xc3\xb6lf") == 0);
    rec_write(r.sector * HUDREC_SECTOR + r.pos, "\ncut o", 6);  // power lost while writing
    hudrec_open(&r, &flash);
    hudrec_add(&r, "next");
    CHECK(strcmp(rec_dump(&r), "\none\nz\xc3\xb6lf\ncut o\nnext") == 0);

    // Several times around, with a restart after each line: the newest lines are all there, in order.
    char line[40];
    for (int i = 0; i < 2000; i++) {
        snprintf(line, sizeof(line), "line %d of the recorder", i);
        hudrec_open(&r, &flash);
        CHECK(hudrec_add(&r, line) == 0);
    }
    const char *s = rec_dump(&r);
    int first, n = 0, v;
    CHECK(sscanf(s, "\nline %d", &first) == 1 && first > 1000 && first < 1800);
    for (; (s = strstr(s, "\nline ")) != NULL; s++, n++) CHECK(sscanf(s, "\nline %d", &v) == 1 && v == first + n);
    CHECK(first + n == 2000);
}

int main(void)
{
    test_wyhud();
    test_hudtext();
    test_ancs();
    test_hudalert();
    test_blitzer();
    test_hudcmd();
    test_batch();
    test_hudnav();
    test_hudroute();
    test_hudroute_destination();
    test_hudroute_hint();
    test_hudroute_reconnect();
    test_hudframes();
    test_hudrec();
    if (failures) {
        printf("%d check(s) failed\n", failures);
        return 1;
    }
    printf("all hudcore tests passed\n");
    return 0;
}

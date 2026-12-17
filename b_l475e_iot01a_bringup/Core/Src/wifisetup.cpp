/*
 * wifisetup.cpp — see wifisetup.h.
 *
 * The passphrase: the shell hands it to save(), which writes it to the
 * flash (in the clear: the module needs it to join, so it can't be hashed)
 * and wipes its own copies. The thread reads it back for each join, hands
 * it to xWifi::join() and wipes its copy; the driver keeps one for its own
 * rejoins. Anyone who can read the QSPI flash can read it.
 *
 * The setup access point: B1 held AP_HOLD_MS (its edges wake the thread,
 * which times the hold) or the shell's `wifi ap`. Its password is made from
 * the RNG the first time in each boot, kept in RAM only and printed in the
 * log (the USB cable is the proof of presence). A join (a stored network,
 * `wifi join`) ends it.
 */

#include <new>
#include <stdio.h>
#include <string.h>
#include "main.h"
#include "cmsis_os2.h"
#include "config.h"
#include "log.h"
#include "flash.h"
#include "board.h"
#include "wifisetup.h"

#if BRINGUP_LITTLEFS

#include "LittleFsBlob.h"
#include "WifiSettings.h"
#include "Ism43362.h"
#include "xWifi.h"
#include "WifiProvisioner.h"   // provision::makePassword()
#include "ram2.h"

namespace {

constexpr uint32_t kJoin = 1u << 0, kScan = 1u << 1, kLeave = 1u << 2, kButton = 1u << 3, kAp = 1u << 4,
                   kStore = 1u << 5;
constexpr size_t kApPassChars = 12;   // about 70 bits (makePassword's alphabet)
constexpr uint8_t kMaxScan = 10;   // xShell::kMaxNets: what the shell shows

void wipe(void *p, size_t n) {
	volatile uint8_t *b = static_cast<volatile uint8_t *>(p);
	while (n--) *b++ = 0;
}

class BringupWifi : public idisplay::iWifiSetup {
public:
	void init() {
		mu_ = osMutexNew(nullptr);
		if (flash_fs() != nullptr) blob_ = new (blobMem_) LittleFsBlob(*flash_fs(), "/etc/wifi");
		WifiSettings s;
		const LittleFsBlob::Load l = load(s);
		if (l == LittleFsBlob::Load::Ok) {
			stored_ = true;
			strcpy(ssid_, s.ssid);
			log_printf("[wifi] stored network: \"%s\"", s.ssid);
		} else if (l == LittleFsBlob::Load::Failed) {
			log_printf("[wifi] /etc/wifi can't be read: set the network again (wifi setup)");
		}
		s.wipe();
		osThreadAttr_t a = {};
		a.name = "wifiset";
		a.stack_size = 2560;   // LittleFS's calls
		a.priority = osPriorityBelowNormal;
		thread_ = osThreadNew(run, this, &a);
	}

	void attach(xWifi &wifi, eswifi::Ism43362 &chip) {
		osMutexAcquire(mu_, osWaitForever);
		chip_ = &chip;
		wifi_ = &wifi;
		osMutexRelease(mu_);
		osThreadFlagsSet(thread_, kJoin);
	}

	bool startScan() override {
		osMutexAcquire(mu_, osWaitForever);
		const bool ok = wifi_ != nullptr && scanState_ != -2;
		if (ok) scanState_ = -2;
		osMutexRelease(mu_);
		if (ok) osThreadFlagsSet(thread_, kScan);
		return ok;
	}

	int scanResults(idisplay::xWifiNetwork *out, uint8_t max) override {
		osMutexAcquire(mu_, osWaitForever);
		const int n = scanState_;
		for (int i = 0; i < n && i < max && i < kMaxScan; ++i) out[i] = nets_[i];
		osMutexRelease(mu_);
		return n;
	}

	bool save(const char *ssid, const char *pass) override {
		if (blob_ == nullptr) return false;
		WifiSettings s;
		if (strlen(ssid) > 32 || strlen(pass) > 64) return false;
		strcpy(s.ssid, ssid);
		strcpy(s.pass, pass);
		uint8_t buf[WifiSettings::kMaxBlob];
		size_t len = 0;
		bool ok = s.encode(buf, sizeof buf, len) && blob_->save(buf, len);
		wipe(buf, sizeof buf);
		s.wipe();
		if (!ok) return false;
		osMutexAcquire(mu_, osWaitForever);
		stored_ = true;
		strcpy(ssid_, ssid);
		osMutexRelease(mu_);
		log_printf("[wifi] network \"%s\" stored", ssid);
		osThreadFlagsSet(thread_, kJoin);
		return true;
	}

	bool forget() override {
		if (blob_ == nullptr || !blob_->erase()) return false;
		osMutexAcquire(mu_, osWaitForever);
		stored_ = false;
		ssid_[0] = 0;
		osMutexRelease(mu_);
		log_printf("[wifi] stored network removed");
		osThreadFlagsSet(thread_, kLeave);
		return true;
	}

	// The shell's `wifi ap`: the name and password to show, and the start
	// left to the thread (xWifi waits for the module).
	bool startAccessPoint(char *ssid, char *pass) override {
		if (!apCredentials(ssid, pass)) return false;
		osThreadFlagsSet(thread_, kAp);
		return true;
	}

	// The module's own setup page (A0) joined a network: from the driver's
	// thread (eswifi::Param::provisioned), so only copied here; this thread
	// stores it.
	void provisioned(const char *ssid, const char *pass) {
		if (strlen(ssid) >= sizeof page_.ssid || strlen(pass) >= sizeof page_.pass) return;
		osMutexAcquire(mu_, osWaitForever);
		page_.wipe();
		strcpy(page_.ssid, ssid);
		strcpy(page_.pass, pass);
		strcpy(joinedSsid_, ssid);
		pageHave_ = true;
		osMutexRelease(mu_);
		if (thread_ != nullptr) osThreadFlagsSet(thread_, kStore);
	}

	// From B1's interrupt.
	void buttonFromIsr() {
		if (thread_ != nullptr) osThreadFlagsSet(thread_, kButton);
	}

	bool trace(unsigned lines) override {
		wifi_trace(lines);
		return true;
	}
	void status(idisplay::xWifiStatus &out) override {
		out = idisplay::xWifiStatus();
		osMutexAcquire(mu_, osWaitForever);
		if (wifi_ != nullptr && wifi_->accessPoint()) {
			xWifi *w = wifi_;
			out.accessPoint = true;
			out.stored = stored_;
			strcpy(out.ssid, apSsid_);
			osMutexRelease(mu_);
			out.joined = w->linkUp();
			if (out.joined && w->hasAddress()) w->address().ip.format(out.address);
			return;
		}
		out.stored = stored_;
		strcpy(out.ssid, stored_ ? ssid_ : joinedSsid_);
		xWifi *w = wifi_;
		eswifi::Ism43362 *c = chip_;
		osMutexRelease(mu_);
		if (w != nullptr && w->linkUp()) {
			out.joined = true;
			if (!out.stored) strcpy(out.ssid, joinedSsid_);
			out.rssi = c->rssi();
			if (w->hasAddress()) w->address().ip.format(out.address);
		}
	}

private:
	// The network the module's page joined, to /etc/wifi (not joined again:
	// the module is on it already).
	void storePage() {
		WifiSettings s;
		osMutexAcquire(mu_, osWaitForever);
		const bool have = pageHave_;
		if (have) s = page_;
		page_.wipe();
		pageHave_ = false;
		osMutexRelease(mu_);
		if (!have) return;
		uint8_t buf[WifiSettings::kMaxBlob];
		size_t len = 0;
		const bool ok = blob_ != nullptr && s.encode(buf, sizeof buf, len) && blob_->save(buf, len);
		wipe(buf, sizeof buf);
		if (ok) {
			osMutexAcquire(mu_, osWaitForever);
			stored_ = true;
			strcpy(ssid_, s.ssid);
			osMutexRelease(mu_);
			log_printf("[wifi] network \"%s\" from the module's setup page stored", s.ssid);
		} else {
			log_printf("[wifi] network \"%s\" from the module's setup page NOT stored (%s): joined until a restart",
			           s.ssid, blob_ == nullptr ? "no flash" : s.valid() ? "the flash refused it" : "not a valid WPA2 passphrase");
		}
		s.wipe();
	}

	LittleFsBlob::Load load(WifiSettings &s) {
		if (blob_ == nullptr) return LittleFsBlob::Load::Failed;
		uint8_t buf[WifiSettings::kMaxBlob];
		size_t len = 0;
		LittleFsBlob::Load l = blob_->load(buf, sizeof buf, len);
		if (l == LittleFsBlob::Load::Ok && !WifiSettings::decode(buf, len, s)) l = LittleFsBlob::Load::Failed;
		wipe(buf, sizeof buf);
		return l;
	}

	static bool rngFill(uint8_t *out, size_t n, void *) { return board_random(out, n) != 0; }

	// The access point's name and password (made the first time), copied
	// out. false: the module isn't up yet, or the RNG gave nothing.
	bool apCredentials(char *ssid, char *pass) {
		osMutexAcquire(mu_, osWaitForever);
		bool ok = chip_ != nullptr;
		if (ok && apPass_[0] == 0) {
			if (!rngStarted_) rngStarted_ = board_rng_init() != 0;
			ok = rngStarted_ && provision::makePassword(apPass_, sizeof apPass_, kApPassChars, rngFill, nullptr);
			if (!ok) wipe(apPass_, sizeof apPass_);
		}
		if (ok) {
			const MacAddress mac = chip_->mac();
			snprintf(apSsid_, sizeof apSsid_, "L475-%02X%02X%02X", mac.b[3], mac.b[4], mac.b[5]);
			strcpy(ssid, apSsid_);
			strcpy(pass, apPass_);
		}
		osMutexRelease(mu_);
		if (!ok) log_printf("[wifi] no access point: %s", chip_ == nullptr ? "the module isn't up yet" : "the RNG gave nothing");
		return ok;
	}

	// B1 went down (or bounced): it must stay down AP_HOLD_MS. Each edge
	// wakes the wait; a release is a level read twice 30 ms apart.
	void button() {
		if (!board_button_pressed()) return;   // a release, or a bounce
		const uint32_t t0 = osKernelGetTickCount();
		log_printf("[wifi] B1 down: hold it %u s for the setup access point", static_cast<unsigned>(AP_HOLD_MS / 1000));
		for (;;) {
			const uint32_t held = osKernelGetTickCount() - t0;
			if (held >= AP_HOLD_MS) break;
			osThreadFlagsWait(kButton, osFlagsWaitAny, AP_HOLD_MS - held);   // an edge, or the time
			if (!board_button_pressed()) {
				osDelay(30);
				if (!board_button_pressed()) {
					log_printf("[wifi] B1 released after %lu ms: no access point",
					           static_cast<unsigned long>(osKernelGetTickCount() - t0));
					return;
				}
			}
		}
		log_printf("[wifi] B1 held %u s", static_cast<unsigned>(AP_HOLD_MS / 1000));
		startAp();
	}

	void startAp() {
		char ssid[33];
		char pass[sizeof apPass_];
		if (!apCredentials(ssid, pass)) return;
		log_printf("[wifi] setup access point \"%s\", WPA2 password %s, channel %u: starting", ssid, pass,
		           static_cast<unsigned>(AP_CHANNEL));
		wifi_socket_tap_arm(AP_SOCKET_TAP_LINES);   // what the module says to a phone, in the log
		const uint32_t t0 = osKernelGetTickCount();
#if WIFI_AP_A0
		log_printf("[wifi] A0: join \"%s\", open http://192.168.10.1/ (the module's own page) and pick a network "
		           "there within %lu min; the module answers only then", ssid,
		           static_cast<unsigned long>(WIFI_AP_A0_TIMEOUT_MS / 60000));
		const uint32_t apWaitMs = WIFI_AP_A0_TIMEOUT_MS + 5000;
#else
		const uint32_t apWaitMs = 20000;
#endif
		const bool ok = wifi_->startAccessPoint(ssid, pass, AP_CHANNEL, apWaitMs);
		wipe(pass, sizeof pass);
		osMutexAcquire(mu_, osWaitForever);
		if (!pageHave_) joinedSsid_[0] = 0;
		osMutexRelease(mu_);
		if (ok && !wifi_->accessPoint()) {
			char a[16] = "?";
			if (wifi_->hasAddress()) wifi_->address().ip.format(a);
			log_printf("[wifi] the module's setup page joined a network after %lu s: %s, the access point shut",
			           static_cast<unsigned long>((osKernelGetTickCount() - t0) / 1000), a);
		} else if (ok) {
			char a[16] = "?";
			if (wifi_->hasAddress()) wifi_->address().ip.format(a);
			log_printf("[wifi] access point up in %lu ms at %s: join \"%s\", then http://%s/ (and UDP echo on :%u)",
			           static_cast<unsigned long>(osKernelGetTickCount() - t0), a, ssid, a,
			           static_cast<unsigned>(WIFI_UDP_ECHO_PORT));
		} else {
			const uint32_t s = (osKernelGetTickCount() - t0) / 1000;
#if WIFI_AP_A0
			// On the board (2026-12-09) a wrong passphrase picked on the page
			// ended A0 with ERROR; the driver starts it again after rejoinMs,
			// and a later pick joins and is stored.
			if (s + 5 < apWaitMs / 1000) {
				log_printf("[wifi] A0 ended after %lu s without a network (refused, or a wrong passphrase picked on "
				           "the page): the module's page starts again in a few seconds, pick the network again",
				           static_cast<unsigned long>(s));
				return;
			}
#endif
			log_printf("[wifi] the access point didn't start (no answer in %lu s)", static_cast<unsigned long>(s));
		}
	}

	static void run(void *self) { static_cast<BringupWifi *>(self)->loop(); }

	void loop() {
		for (;;) {
			const uint32_t f = osThreadFlagsWait(kJoin | kScan | kLeave | kButton | kAp | kStore, osFlagsWaitAny, osWaitForever);
			if (f & 0x80000000u) continue;   // an error code
			if (f & kLeave) {
				wifi_->leave(5000);
				joinedSsid_[0] = 0;
			}
			if (f & kJoin) join();
			if (f & kScan) scan();
			if (f & kButton) button();
			if (f & kAp) startAp();
			if (f & kStore) storePage();
		}
	}

	void join() {
		WifiSettings s;
		const LittleFsBlob::Load l = load(s);
		if (l != LittleFsBlob::Load::Ok) {
			s.wipe();
			if (l == LittleFsBlob::Load::Missing && WIFI_SSID[0] != 0 && strcmp(WIFI_SSID, "your-ssid") != 0) {
				strcpy(s.ssid, WIFI_SSID);   // the firmware's (config.h): nothing stored
				strcpy(s.pass, WIFI_PASS);
			} else {
				log_printf("[wifi] no network to join: log in on this terminal and type wifi setup (or wifi join)");
				return;
			}
		}
		if (!s.autoJoin) { s.wipe(); return; }
		log_printf("[wifi] joining \"%s\"...", s.ssid);
		const uint32_t t0 = osKernelGetTickCount();
		const bool ok = wifi_->join(s.ssid, s.pass, 30000);
		osMutexAcquire(mu_, osWaitForever);
		strcpy(joinedSsid_, s.ssid);
		osMutexRelease(mu_);
		if (ok) {
			// The RSSI comes from CR, polled every linkPollMs once joined: 0 until then.
			log_printf("[wifi] joined \"%s\" in %lu ms", s.ssid, static_cast<unsigned long>(osKernelGetTickCount() - t0));
		} else {
			log_printf("[wifi] join of \"%s\" failed (password, a 2.4 GHz WPA/WPA2 network, in range?); "
			           "the driver tries again every 10 s", s.ssid);
		}
		s.wipe();
	}

	void scan() {
		WifiNetwork found[kMaxScan];
		const int n = wifi_->scan(found, kMaxScan, 20000);
		osMutexAcquire(mu_, osWaitForever);
		for (int i = 0; i < n && i < kMaxScan; ++i) {
			memcpy(nets_[i].ssid, found[i].ssid, sizeof nets_[i].ssid);
			nets_[i].rssi = found[i].rssi;
			nets_[i].channel = found[i].channel;
			nets_[i].security = static_cast<uint8_t>(found[i].security);
		}
		scanState_ = n < 0 ? -1 : n;
		osMutexRelease(mu_);
		log_printf("[wifi] scan: %d networks", n);
	}

	osMutexId_t mu_ = nullptr;
	osThreadId_t thread_ = nullptr;
	alignas(LittleFsBlob) uint8_t blobMem_[sizeof(LittleFsBlob)];
	LittleFsBlob *blob_ = nullptr;
	xWifi *wifi_ = nullptr;
	eswifi::Ism43362 *chip_ = nullptr;
	bool stored_ = false;
	char ssid_[33] = {0};
	char joinedSsid_[33] = {0};
	int scanState_ = -1;
	idisplay::xWifiNetwork nets_[kMaxScan] = {};
	bool rngStarted_ = false;
	char apSsid_[33] = {0};
	char apPass_[kApPassChars + 1] = {0};   // this boot's; RAM only
	WifiSettings page_;                     // from the module's page, until stored (then wiped)
	bool pageHave_ = false;
};

RAM2_BSS BringupWifi g_setup;
bool g_init = false;

}  // namespace

idisplay::iWifiSetup *wifisetup() { return g_init ? &g_setup : nullptr; }

void wifisetup_init() {
	g_setup.init();
	g_init = true;
}

void wifisetup_attach(xWifi &wifi, eswifi::Ism43362 &chip) {
	if (g_init) g_setup.attach(wifi, chip);
}

void wifisetup_button_from_isr() {
	if (g_init) g_setup.buttonFromIsr();
}

void wifisetup_provisioned(void *, const char *ssid, const char *pass, uint8_t) {
	if (g_init) g_setup.provisioned(ssid, pass);
}

#else  // no LittleFS: no store, no setup

idisplay::iWifiSetup *wifisetup() { return nullptr; }
void wifisetup_init() {}
void wifisetup_attach(xWifi &, eswifi::Ism43362 &) {}
void wifisetup_button_from_isr() {}
void wifisetup_provisioned(void *, const char *, const char *, uint8_t) {}

#endif

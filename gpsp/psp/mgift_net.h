/* mgift_net.h — infrastructure-Wi-Fi bring-up for Mystery Gift.
 *
 * WHY THIS IS A SEPARATE STACK FROM THE TRADING LINK.  GBAdhoc's shipped
 * wireless feature is sceNetAdhoc PDP: IBSS (ad-hoc) mode, MAC-addressed,
 * port 0x4A4B, driven by netdrv/transport_adhoc.c.  The Mystery Gift Station is
 * an Android phone, and stock Android cannot create an IBSS -- so the phone is
 * the ACCESS POINT and the PSP associates with it as a station.  That is
 * infrastructure mode: a different radio mode, a different SDK (sceNetApctl +
 * sceNetInet rather than sceNetAdhocctl + PDP), and it cannot be up at the same
 * time as ad-hoc.
 *
 * Owns AP association, the temporary PSP network profile and the MGC2 UDP
 * parcel socket. The phone uploads card plus game-specific redemption scripts;
 * mgift_cart.c then speaks the game's wireless protocol locally.
 * Infrastructure Mystery Gift and ad-hoc trading remain mutually exclusive.
 */
#ifndef MGIFT_NET_H
#define MGIFT_NET_H

#include <stdint.h>

/* Ports.  The phone listens on 5394 and we listen on 21064 -- inherited from
 * the app's original design and kept so its existing socket setup still fits. */
#define MGNET_LISTEN_PORT   21064
#define MGNET_STATION_PORT  5394
#define MGNET_AUTO_SSID "Mystery Gift"

enum
{
   MGNET_OK                  = 0,
   MGNET_ERR_BUSY            = -1,  /* a trading session is up (interlock) */
   MGNET_ERR_WLAN_OFF        = -2,  /* hardware WLAN switch is off */
   MGNET_ERR_MODULES         = -3,  /* sceUtilityLoadNetModule failed */
   MGNET_ERR_NET_INIT        = -4,  /* sceNetInit failed */
   MGNET_ERR_INET_INIT       = -5,  /* sceNetInetInit failed */
   MGNET_ERR_APCTL_INIT      = -6,  /* sceNetApctlInit failed */
   MGNET_ERR_NO_CONFIG       = -7,  /* no stored network profile to connect */
   MGNET_ERR_CONNECT         = -8,  /* sceNetApctlConnect failed */
   MGNET_ERR_CONNECT_TIMEOUT = -9,  /* never reached GOT_IP */
   MGNET_ERR_ALREADY         = -12, /* already up */
   MGNET_ERR_CANCELLED       = -13  /* the cancel hook asked (mgnet_set_cancel) */
};

/* Polled while mgnet_wifi_up waits for the association (up to timeout_us):
 * nonzero ends the wait as a failure, MGNET_ERR_CANCELLED, with the partial
 * init unwound.  NULL (the default) = no cancel.  Online play's LINKING
 * screen sets it for its bring-up (O cancels; HW-1 r4-L3). */
void mgnet_set_cancel(int (*cancel)(void));

/* Associate with a stored network profile. `conf` is 1-based;
 * 0 selects/creates the open MGNET_AUTO_SSID profile. `timeout_us`
 * 0 = default 30 s.  Blocks the caller while associating, exactly as
 * adhoc_transport_init does.  On any failure the partial init is unwound. */
int  mgnet_wifi_up(int conf, unsigned timeout_us);

/* Reverse teardown.  Idempotent, and correct after a partial/failed up(). */
void mgnet_wifi_down(void);

int  mgnet_wifi_is_up(void);

/* Diagnosis for a build with no log: which rung of the ladder we reached or
 * failed at, and the SCE error that did it. */
const char *mgnet_stage(void);
unsigned    mgnet_last_sce(void);
/* online_usb.c: a bring-up refused before it started; why becomes the stage */
void mgnet_note_refusal(const char *why);

/* "192.168.43.17", or "" if apctl has not handed us one. */
const char *mgnet_local_ip(void);

/* ---- MGC2 parcel carrier ------------------------------------------------
 * One bounded datagram carries a 332-byte Wonder Card and relocatable scripts.
 * Layout and limits: mgift_payload.h and docs/MYSTERY-GIFT-DELIVERY.md.
 * MGA2 replies echo the parcel ID and say accepted, busy or invalid. Acceptance
 * means the emulator queued the parcel; the game still receives and saves it. */
#include "mgift_payload.h"

/* Open/close the listening socket.  The network must already be up. */
int  mgnet_card_open(void);
void mgnet_card_close(void);

/* Non-blocking.  Returns 1 and fills `out` when a valid parcel arrives; 0 otherwise.
 * Caller must reply after mgift_cart_set_parcel decides acceptance. Invalid
 * MGC2 parcels receive an invalid response directly. */
int  mgnet_card_poll(mgift_parcel *out);
void mgnet_card_reply(uint32_t id, unsigned result);

/* ---- the temporary connection profile -------------------------------------
 *
 * WHY A PROFILE HAS TO EXIST AT ALL.  sceNetApctlConnect() takes a stored
 * profile INDEX -- there is no call that takes an SSID and a key.  So something
 * must be in a slot before we can associate, even though we already know both.
 *
 * Automatic reuses any saved profile matching the open SSID, DHCP, automatic
 * DNS and no proxy. Otherwise it creates a free slot named GBAdhoc Mystery Gift.
 * A successful profile stays for the next session. Existing connections are
 * never overwritten or deleted; a newly created profile is removed on failure.
 *
 * Note the odd shape of that API: sceUtilitySetNetParam writes to configuration
 * ZERO, a scratch slot, and sceUtilityCreateNetParam CLEARS zero as a side
 * effect.  So the order has to be create the slot, then fill in zero, then copy
 * zero over the slot.  Doing it in the obvious order silently writes nothing.
 *
 * The display name and SSID are separate: matching is by credentials, not name. */
#define MGNET_PROFILE_NAME "GBAdhoc Mystery Gift"

/* Select/create an open profile after APCTL init. Key must be empty or NULL.
 * Return its 1-based slot, or <0 on error. */
int  mgnet_profile_ensure(const char *ssid, const char *key);

/* Failure cleanup: delete only a profile created by the current attempt. */
void mgnet_profile_release(void);

/* The Network picker (Online and Mystery Gift).  Choices are 0 = Automatic
 * and each saved connection by its 1-based slot NUMBER: the XMB does not
 * compact slots, so they can have gaps.
 *   mgnet_pick(sel, 0)   re-reads the saved slots (once per screen visit)
 *                        and returns sel if it still exists, else the first
 *                        saved slot, else Automatic;
 *   mgnet_pick(sel, +-1) the next / previous choice, wrapping.
 * mgnet_config_label: the connection's name, "connection N" if it has none,
 * or "Automatic (Mystery Gift)" for 0. */
int  mgnet_pick(int sel, int dir);
/* The Online picker: mgnet_pick without Automatic, so 0 only when nothing is
 * saved (a 0 from an older config becomes the first saved slot).  Automatic
 * writes the open "GBAdhoc Mystery Gift" profile into the console's network
 * settings, which online play has no use for; online_psp_up refuses 0. */
int  mgnet_pick_saved(int sel, int dir);
void mgnet_config_label(int sel, char *out, unsigned out_sz);
/* The Online picker's last choice after the saved connections: USB (via PC),
 * online play over the USB cable and GBAdhoc Link on a PC (docs/USB-LINK.md).
 * Above the ten XMB slots; online_link.h OL_NET_USB is the same number. */
#define MGNET_USB 11
void mgnet_usb_label(char *out, unsigned out_sz);   /* online_psp.c */

#endif /* MGIFT_NET_H */

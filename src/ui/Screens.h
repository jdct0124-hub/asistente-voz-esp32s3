/*
 * Screens.h — Las tres pantallas. Medidas en pixeles, apaisado 320x240.
 */
#ifndef UI_SCREENS_H
#define UI_SCREENS_H

#include "../config/PantallaConfig.h"
#include "../equipos/Borrador.h"
#include "../rutinas/Rutina.h"
#include "../display/TouchCalib.h"
#include "Draw.h"
#include "KeyboardLayout.h"
#include "QrCode.h"
#include "Ui.h"

/* ── CHAT: cabecera, burbujas, barra de escribir y teclado ── */
class ChatScreen : public Screen {
public:
    void enter(uint32_t now) override;
    void update(uint32_t now) override;
    bool needsRender(uint32_t now) override;
    void render(Frame& f, uint32_t now) override;
    void onDown(int16_t x, int16_t y, uint32_t now) override;
    void onMove(int16_t x, int16_t y, uint32_t now) override;
    void onHold(uint32_t now) override;
    void onTap(int16_t x, int16_t y, uint32_t now) override;
    void onRelease() override;
    bool canDrag(int16_t x, int16_t y) const override;
    void onDrag(int16_t dy) override;
    bool showTabs() const override { return !kbOpen_; }
    int16_t qrButtonCx() const override { return 262; }   /* a la izquierda del micro */

    void setKeyboard(bool open);
    void insert(const char* utf8);

private:
    static constexpr size_t kMaxInput = 200;
    int16_t chatBottom() const;
    void    renderMessages(Frame& f, uint32_t now);
    void    renderHeader(Frame& f, uint32_t now);
    void    renderInput(Frame& f, uint32_t now);
    void    renderKeyboard(Frame& f);
    void    backspace();
    void    send();
    void    autoCap();
    bool    scrollButtonHit(int16_t x, int16_t y) const;

    kb::Layout kb_{SCREEN_H - kb::kHeight};
    bool     kbOpen_ = false;
    int      pressed_ = -1;          /* tecla bajo el dedo */
    bool     sendPressed_ = false;
    char     input_[kMaxInput + 1] = {};
    size_t   inputLen_ = 0;
    int32_t  scroll_ = 0;            /* px desde el fondo; 0 = siguiendo lo ultimo */
    int32_t  maxScroll_ = 0;
    int32_t  lastTotalH_ = 0;        /* para no mover la vista si se lee mas arriba */
    uint32_t seenRevision_ = 0xFFFFFFFF;
    bool     dirty_ = true;
    uint32_t phase_ = 0;             /* animaciones: cursor y puntos */
    uint32_t repeatAt_ = 0;          /* auto-repeticion del borrado */
    uint8_t  voiceState_ = 0xFF;
    uint32_t micPhase_ = 0;
};

struct Device;

/* ── EQUIPOS: tarjetas de los dispositivos y detalle de uno ── */
class DevicesScreen : public Screen {
public:
    void enter(uint32_t now) override;
    bool needsRender(uint32_t now) override;
    void render(Frame& f, uint32_t now) override;
    void onDown(int16_t x, int16_t y, uint32_t now) override;
    void onHold(uint32_t now) override;
    void onTap(int16_t x, int16_t y, uint32_t now) override;
    void onRelease() override;
    bool canDrag(int16_t x, int16_t y) const override;
    void onDrag(int16_t dy) override;
    int16_t qrButtonCx() const override { return SCREEN_W - 22; }

    /* aviso de unos segundos en la cabecera ("«Luz» creado") */
    static void anunciar(const char* msg);

private:
    int     rowAt(int16_t x, int16_t y) const;
    void    renderHeader(Frame& f, const char* title, const char* sub, bool back);
    void    renderTile(Frame& f, const Device& d, int16_t x, int16_t y, bool pressed);
    void    renderList(Frame& f);

    int      pressed_ = -1;          /* tarjeta bajo el dedo */
    int32_t  scroll_ = 0;
    uint32_t hash_ = 0, lastPoll_ = 0;
    uint32_t downAt_ = 0;
    bool     longFired_ = false;     /* el mantener ya abrio el detalle */
    static constexpr int kMaxPills = 6;   /* rutinas encima de las tarjetas (v3.4) */
    int16_t  pillX_[kMaxPills] = {}, pillW_[kMaxPills] = {};
    int8_t   pillRut_[kMaxPills] = {};
    int      nPills_ = 0;
    uint32_t rutRev_ = 0, flashUntil_ = 0;
    char     flash_[40] = "";
    bool     dirty_ = true;
};

/* ── EQUIPO: un equipo abierto (v5; antes el modo detalle de la lista) ── */
class DeviceScreen : public Screen {
public:
    static void abrir(uint8_t id);   /* va a esta pantalla con ese equipo */

    void enter(uint32_t now) override;
    bool needsRender(uint32_t now) override;
    void render(Frame& f, uint32_t now) override;
    void onDown(int16_t x, int16_t y, uint32_t now) override;
    void onMove(int16_t x, int16_t y, uint32_t now) override;
    void onTap(int16_t x, int16_t y, uint32_t now) override;
    void onRelease() override;

private:
    Device* dispositivo() const;
    void    renderDetalle(Frame& f, Device& d);

    uint8_t  id_ = 0;
    bool     sliding_ = false;
    int      slideValue_ = -1;
    uint32_t hash_ = 0, lastPoll_ = 0, lastLive_ = 0;
    bool     armed_ = false;         /* "Borrar" pide un segundo toque */
    uint32_t armedUntil_ = 0;
    bool     dirty_ = true;
};

/* ── ESTADO: el Panel de la web ── */
class StatusScreen : public Screen {
public:
    void enter(uint32_t now) override;
    bool needsRender(uint32_t now) override;
    void render(Frame& f, uint32_t now) override;
    bool canDrag(int16_t x, int16_t y) const override;
    void onDrag(int16_t dy) override;
    int16_t qrButtonCx() const override { return SCREEN_W - 22; }

private:
    int32_t  layout(Frame* f, uint32_t now);
    int32_t  scroll_ = 0, maxScroll_ = 0;
    uint32_t lastAt_ = 0;
    bool     dirty_ = true;
};

/* ── AJUSTES: lista desplazable ── */
class SettingsScreen : public Screen {
public:
    void enter(uint32_t now) override;
    void leave() override;
    bool needsRender(uint32_t now) override;
    void render(Frame& f, uint32_t now) override;
    void onDown(int16_t x, int16_t y, uint32_t now) override;
    void onHold(uint32_t now) override;
    void onTap(int16_t x, int16_t y, uint32_t now) override;
    void onRelease() override;
    bool canDrag(int16_t x, int16_t y) const override;
    void onDrag(int16_t dy) override;
    int16_t qrButtonCx() const override { return SCREEN_W - 22; }

private:
    int  rowAt(int16_t y) const;
    void step(int row, int dir);
    void action(int row, uint32_t now);

    int32_t  scroll_ = 0;
    int32_t  maxScroll_ = 0;
    bool     dirty_ = true;
    int      pressedRow_ = -1;
    int      pressedDir_ = 0;        /* -1 / +1 en un paso a paso */
    uint32_t repeatAt_ = 0;
    int      armedRow_ = -1;         /* acciones que piden un segundo toque */
    uint32_t armedUntil_ = 0;
    uint32_t infoAt_ = 0;
};

/* ── RED WIFI: elegir red y escribir la contrasena (v3.3) ── */
class WifiScreen : public Screen {
public:
    void enter(uint32_t now) override;
    void leave() override;
    void update(uint32_t now) override;
    bool needsRender(uint32_t now) override;
    void render(Frame& f, uint32_t now) override;
    bool showTabs() const override { return phase_ != Phase::TYPING; }
    void onDown(int16_t x, int16_t y, uint32_t now) override;
    void onMove(int16_t x, int16_t y, uint32_t now) override;
    void onHold(uint32_t now) override;
    void onTap(int16_t x, int16_t y, uint32_t now) override;
    void onRelease() override;
    bool canDrag(int16_t x, int16_t y) const override;
    void onDrag(int16_t dy) override;

private:
    enum class Phase : uint8_t { LIST, TYPING, TESTING };
    static constexpr int kMaxNets = 16;
    struct Net_ {
        char    ssid[33];
        uint8_t pct;
        bool    secure, current;
    };
    void  startScan(uint32_t now);
    void  pollScan(uint32_t now);
    int   rowAt(int16_t y) const;
    void  beginTyping(bool askName, const char* ssid);
    char* field(size_t*& len, size_t& cap);
    void  type(const char* utf8, uint32_t now);
    void  erase();
    void  submit(uint32_t now);
    void  wipe();                    /* borra la clave escrita de la RAM */
    void  renderHeader(Frame& f, const char* title, const char* sub, bool refresh);
    void  spinner(Frame& f, int16_t cx, int16_t cy, int16_t r, uint32_t now, uint16_t color);
    void  renderList(Frame& f, uint32_t now);
    void  renderTyping(Frame& f, uint32_t now);
    void  renderTesting(Frame& f, uint32_t now);

    Phase    phase_ = Phase::LIST;
    Net_     nets_[kMaxNets] = {};
    int      count_ = 0;
    bool     scanning_ = false;
    uint8_t  scanTries_ = 0;
    uint32_t scanAt_ = 0;
    int32_t  scroll_ = 0;
    int      pressed_ = -1;
    kb::Layout kb_{SCREEN_H - kb::kHeight};
    bool     askName_ = false, nameDone_ = false, show_ = false;
    char     ssid_[33] = "";
    char     name_[33] = "";
    size_t   nameLen_ = 0;
    char     pass_[64] = "";
    size_t   passLen_ = 0;
    uint32_t peekUntil_ = 0, repeatAt_ = 0, testAt_ = 0;
    uint8_t  lastTest_ = 0;
    uint32_t tick_ = 0;
    bool     dirty_ = true;
};

/* ── RELOJ EN REPOSO (v3.4) ── */
class ClockScreen : public Screen {
public:
    void enter(uint32_t now) override;
    bool needsRender(uint32_t now) override;
    void render(Frame& f, uint32_t now) override;
    bool showTabs() const override { return false; }
    void onTap(int16_t x, int16_t y, uint32_t now) override;

private:
    uint32_t tick_ = 0;
    bool     dirty_ = true;
};

/* ── RUTINAS (v3.4): lista, editor y acciones ── */
class RoutinesScreen : public Screen {
public:
    void enter(uint32_t now) override;
    bool needsRender(uint32_t now) override;
    void render(Frame& f, uint32_t now) override;
    bool showTabs() const override { return phase_ != Phase::TYPE; }
    void onDown(int16_t x, int16_t y, uint32_t now) override;
    void onMove(int16_t x, int16_t y, uint32_t now) override;
    void onHold(uint32_t now) override;
    void onTap(int16_t x, int16_t y, uint32_t now) override;
    void onRelease() override;
    bool canDrag(int16_t x, int16_t y) const override;
    void onDrag(int16_t dy) override;

private:
    enum class Phase : uint8_t { LIST, EDIT, PICK, TYPE };
    struct Item_ {
        uint8_t tipo;
        int8_t  idx;
        int16_t h;
    };
    int     items(Item_* out) const;
    int32_t contentHeight() const;
    void    clampScroll();
    void    startEdit(int idx);
    void    startType(bool nombre);
    void    toast(const char* msg, uint32_t now);
    void    tapList(int16_t x, int16_t y, uint32_t now);
    void    tapEdit(int16_t x, int16_t y, uint32_t now);
    void    tapPick(int16_t y);
    void    tapType(int16_t x, int16_t y, uint32_t now);
    void    renderHeader(Frame& f, const char* title, const char* sub, bool plus);
    void    renderList(Frame& f);
    void    renderEdit(Frame& f);
    void    renderPick(Frame& f);
    void    renderType(Frame& f);

    Phase           phase_ = Phase::LIST;
    rutinas::Rutina edit_;
    int             editIdx_ = 0;
    int32_t         scroll_ = 0;
    int             pressed_ = -1;
    int16_t         downY_ = 0;
    bool            armed_ = false;
    uint32_t        armedUntil_ = 0;
    kb::Layout      kb_{SCREEN_H - kb::kHeight};
    bool            typingName_ = true;
    char            buf_[64] = "";
    size_t          len_ = 0;
    uint32_t        repeatAt_ = 0, blink_ = 0;
    draw::Toast     toast_;
    uint32_t        seenRev_ = 0;
    bool            dirty_ = true;
};

/* ── NUEVO EQUIPO (v3.5): tipo, nombre y pines ── */
class NewDeviceScreen : public Screen {
public:
    void enter(uint32_t now) override;
    void leave() override;
    bool needsRender(uint32_t now) override;
    void render(Frame& f, uint32_t now) override;
    bool showTabs() const override { return phase_ != Phase::NOMBRE; }
    void onDown(int16_t x, int16_t y, uint32_t now) override;
    void onMove(int16_t x, int16_t y, uint32_t now) override;
    void onHold(uint32_t now) override;
    void onTap(int16_t x, int16_t y, uint32_t now) override;
    void onRelease() override;

private:
    enum class Phase : uint8_t { TIPO, NOMBRE, PINES };
    void elegirTipo(int t);
    void empezarNombre();
    void empezarPines();
    void tapNombre(int16_t y);
    void tapPines(int16_t x, int16_t y, uint32_t now);
    void crear(uint32_t now);
    void toast(const char* msg, uint32_t now);
    void renderHeader(Frame& f, const char* title, const char* paso);
    void renderTipo(Frame& f);
    void renderNombre(Frame& f);
    void renderPines(Frame& f);

    Phase             phase_ = Phase::TIPO;
    equipos::Borrador b_;
    int               pressed_ = -1;
    kb::Layout        kb_{SCREEN_H - kb::kHeight};
    char              buf_[equipos::kNombre] = "";
    size_t            len_ = 0;
    char              error_[48] = "";
    char              info_[64] = "";
    uint32_t          repeatAt_ = 0, blink_ = 0;
    draw::Toast       toast_;
    bool              dirty_ = true;
};

/* ── CALIBRAR TACTIL: 5 cruces + ajuste afin + prueba ── */
class CalibScreen : public Screen {
public:
    static constexpr uint8_t kPoints = 5;
    void enter(uint32_t now) override;
    void leave() override;
    void update(uint32_t now) override;
    bool needsRender(uint32_t) override { return dirty_; }
    void render(Frame& f, uint32_t now) override;
    bool rawTouch() const override { return phase_ == Phase::POINTS; }
    bool showTabs() const override { return false; }
    void onDown(int16_t x, int16_t y, uint32_t now) override;
    void onMove(int16_t x, int16_t y, uint32_t now) override { onDown(x, y, now); }
    void onTap(int16_t x, int16_t y, uint32_t now) override;

private:
    enum class Phase : uint8_t { NO_TOUCH, POINTS, TEST, ERROR };
    void startPoints(uint32_t now);
    void samplePoint(uint32_t now);
    void finishPoints(uint32_t now);

    Phase    phase_ = Phase::POINTS;
    uint8_t  idx_ = 0;
    RawPoint raw_[kPoints] = {};
    int32_t  sumX_ = 0, sumY_ = 0;
    uint8_t  count_ = 0, skip_ = 0;
    bool     reading_ = false;
    uint32_t blockUntil_ = 0, lastSample_ = 0;
    Affine   previous_{};
    bool     saved_ = false;
    float    residual_ = 0.0f;
    int16_t  dotX_ = -1, dotY_ = -1;
    bool     dirty_ = true;
};

/* ── QR DE LA WEB: para abrirla desde el movil ── */
class QrScreen : public Screen {
public:
    void enter(uint32_t now) override;
    bool needsRender(uint32_t now) override;
    void render(Frame& f, uint32_t now) override;
    bool showTabs() const override { return false; }
    void onTap(int16_t x, int16_t y, uint32_t now) override;

private:
    void refresh();                  /* rehace el QR si cambio la red o la IP */

    qr::Code code_;
    char     ssid_[33] = "";
    char     url_[48] = "";
    uint32_t checkAt_ = 0;
    bool     dirty_ = true;
};

#endif  // UI_SCREENS_H

// Image viewer - shows PNGs and JPEGs from the microSD card.
// Put files in /images (or the card root). Large photos are fine: JPEGs are
// decoded at a reduced scale so they fit the 172x320 panel.
#include "apps.h"
#include "ui.h"

#include <SD_MMC.h>
#include <PNGdec.h>
#include <JPEGDEC.h>

static const char *kDirs[] = {"/images", "/"};
static const int kMaxFiles = 64;

static PNG png;
static JPEGDEC jpg;
static File imgFile;

static int16_t sOffX = 0, sOffY = 0;

// --- PNG plumbing (streams from the card rather than loading whole) ---------
static void *pngOpen(const char *name, int32_t *size) {
  imgFile = SD_MMC.open(name, FILE_READ);
  if (!imgFile) return nullptr;
  *size = imgFile.size();
  return &imgFile;
}
static void pngClose(void *) { if (imgFile) imgFile.close(); }
static int32_t pngRead(PNGFILE *h, uint8_t *buf, int32_t len) {
  return ((File *)h->fHandle)->read(buf, len);
}
static int32_t pngSeek(PNGFILE *h, int32_t pos) {
  return ((File *)h->fHandle)->seek(pos) ? pos : 0;
}
static int pngDraw(PNGDRAW *draw) {
  uint16_t line[PANEL_W];
  png.getLineAsRGB565(draw, line, PNG_RGB565_LITTLE_ENDIAN, 0xFFFFFFFF);
  int w = draw->iWidth > PANEL_W ? PANEL_W : draw->iWidth;
  gfx->draw16bitRGBBitmap(sOffX, sOffY + draw->y, line, w, 1);
  return 1;
}

// --- JPEG plumbing ----------------------------------------------------------
static void *jpgOpen(const char *name, int32_t *size) {
  imgFile = SD_MMC.open(name, FILE_READ);
  if (!imgFile) return nullptr;
  *size = imgFile.size();
  return &imgFile;
}
static void jpgClose(void *) { if (imgFile) imgFile.close(); }
static int32_t jpgRead(JPEGFILE *h, uint8_t *buf, int32_t len) {
  return ((File *)h->fHandle)->read(buf, len);
}
static int32_t jpgSeek(JPEGFILE *h, int32_t pos) {
  return ((File *)h->fHandle)->seek(pos) ? pos : 0;
}
static int jpgDraw(JPEGDRAW *draw) {
  gfx->draw16bitRGBBitmap(sOffX + draw->x, sOffY + draw->y,
                          draw->pPixels, draw->iWidth, draw->iHeight);
  return 1;
}

class ImageViewer : public App {
 public:
  const char *name() const override { return "IMG"; }

  void onEnter() override {
    dirty_ = true;
    // Rescan while empty so files copied onto the card after boot show up
    // without a reflash.
    if (!scanned_ || count_ == 0) { scan(); scanned_ = true; }
  }

  bool render() override {
    if (count_ > 0 && millis() - lastSwitch_ > 6000) {
      lastSwitch_ = millis();
      index_ = (index_ + 1) % count_;
      dirty_ = true;
    }
    if (!dirty_) return false;
    dirty_ = false;

    gfx->fillScreen(C_BLACK);

    if (!sdAvailable()) {
      header("imgview");
      tFieldFit(8, 34, 2, "SD", "NO CARD", C_ALERT);
      tPrint(8, 70, 2, C_PHOS_MID, "INSERT A");
      tPrint(8, 92, 2, C_PHOS_MID, "MICROSD");
      tPrint(8, 120, 2, C_PHOS, "FAT32");
    } else if (count_ == 0) {
      header("imgview");
      tFieldFit(8, 34, 2, "IMG", "NONE", C_ALERT);
      tPrint(8, 70, 2, C_PHOS_MID, "COPY .PNG");
      tPrint(8, 92, 2, C_PHOS_MID, "OR .JPG");
      tPrint(8, 120, 2, C_PHOS, "/images");
      tPrint(8, 150, 2, C_PHOS_MID, "THEN OPEN");
      tPrint(8, 172, 2, C_PHOS_MID, "THIS APP");
    } else {
      show(files_[index_]);
      return true;
    }

    tCorners(C_PHOS_DARK);
    tScanlines();
    return true;
  }

 private:
  bool scanned_ = false, dirty_ = true;
  int count_ = 0, index_ = 0;
  uint32_t lastSwitch_ = 0;
  char files_[kMaxFiles][64];

  void header(const char *cmd) {
    tPrint(8, 6, 1, C_PHOS_MID, "root@esp32-s3");
    tPrint(8 + 13 * 6, 6, 1, C_PHOS_DARK, ":~$ %s", cmd);
    tRule(20, C_PHOS_DARK);
  }

  static bool hasExt(const String &n, const char *lower, const char *upper) {
    return n.endsWith(lower) || n.endsWith(upper);
  }

  void scan() {
    count_ = 0;
    if (!sdAvailable()) return;
    for (const char *d : kDirs) {
      File dir = SD_MMC.open(d);
      if (!dir || !dir.isDirectory()) continue;
      for (File f = dir.openNextFile(); f && count_ < kMaxFiles; f = dir.openNextFile()) {
        if (f.isDirectory()) continue;
        String path = String(f.path());
        String base = String(f.name());
        // macOS writes "._name" resource forks and dotfiles onto FAT volumes;
        // they are not images and would fail to decode.
        if (base.startsWith("._") || base.startsWith(".")) continue;
        if (hasExt(path, ".png", ".PNG") || hasExt(path, ".jpg", ".JPG") ||
            hasExt(path, ".jpeg", ".JPEG")) {
          snprintf(files_[count_], sizeof(files_[0]), "%s", path.c_str());
          count_++;
        }
      }
      dir.close();
      if (count_ > 0) break;  // prefer /images if it had anything
    }
    Serial.printf("[img] found %d image(s)\n", count_);
  }

  void fail(const char *why, const char *path) {
    header("imgview");
    tPrint(8, 40, 2, C_ALERT, "%s", why);
    const char *base = strrchr(path, '/');
    tPrintFit(8, 70, 2, C_PHOS_MID, "%s", base ? base + 1 : path);
    tCorners(C_PHOS_DARK);
    tScanlines();
  }

  void caption(const char *path) {
    gfx->fillRect(0, PANEL_H - 18, PANEL_W, 18, C_BLACK);
    const char *base = strrchr(path, '/');
    tPrint(6, PANEL_H - 14, 1, C_PHOS_MID, "%.20s", base ? base + 1 : path);
    tPrint(PANEL_W - 44, PANEL_H - 14, 1, C_PHOS_DARK, "%d/%d", index_ + 1, count_);
  }

  void show(const char *path) {
    String p = String(path);
    if (hasExt(p, ".png", ".PNG")) showPng(path);
    else showJpg(path);
  }

  void showPng(const char *path) {
    if (png.open(path, pngOpen, pngClose, pngRead, pngSeek, pngDraw) != PNG_SUCCESS) {
      fail("PNG FAILED", path);
      return;
    }
    sOffX = (PANEL_W - png.getWidth()) / 2;
    sOffY = (PANEL_H - png.getHeight()) / 2;
    if (sOffX < 0) sOffX = 0;
    if (sOffY < 0) sOffY = 0;
    png.decode(nullptr, 0);
    png.close();
    caption(path);
  }

  void showJpg(const char *path) {
    if (!jpg.open(path, jpgOpen, jpgClose, jpgRead, jpgSeek, jpgDraw)) {
      fail("JPG FAILED", path);
      return;
    }
    jpg.setPixelType(RGB565_LITTLE_ENDIAN);

    // Phone photos are far larger than 172x320, so pick the largest built-in
    // reduction that still fits rather than decoding at full resolution.
    int w = jpg.getWidth(), h = jpg.getHeight();
    int opt = 0, div = 1;
    if (w > PANEL_W * 8 || h > PANEL_H * 8)      { opt = JPEG_SCALE_EIGHTH; div = 8; }
    else if (w > PANEL_W * 4 || h > PANEL_H * 4) { opt = JPEG_SCALE_EIGHTH; div = 8; }
    else if (w > PANEL_W * 2 || h > PANEL_H * 2) { opt = JPEG_SCALE_QUARTER; div = 4; }
    else if (w > PANEL_W || h > PANEL_H)         { opt = JPEG_SCALE_HALF;   div = 2; }

    sOffX = (PANEL_W - w / div) / 2;
    sOffY = (PANEL_H - h / div) / 2;
    if (sOffX < 0) sOffX = 0;
    if (sOffY < 0) sOffY = 0;

    if (!jpg.decode(0, 0, opt)) {
      jpg.close();
      fail("JPG DECODE", path);
      return;
    }
    jpg.close();
    caption(path);
  }
};

App *makeImageViewer() { return new ImageViewer(); }

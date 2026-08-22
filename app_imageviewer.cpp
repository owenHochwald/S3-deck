// Image viewer - shows PNGs found on the microSD card.
// Put .png files in /images (or the card root) sized 172x320 or smaller.
#include "apps.h"
#include "ui.h"

#include <SD_MMC.h>
#include <PNGdec.h>

static const char *kDirs[] = {"/images", "/"};
static const int kMaxFiles = 64;

static PNG png;
static File pngFile;

// PNGdec callbacks - it streams the file rather than loading it whole.
static void *pngOpen(const char *name, int32_t *size) {
  pngFile = SD_MMC.open(name, FILE_READ);
  if (!pngFile) return nullptr;
  *size = pngFile.size();
  return &pngFile;
}
static void pngClose(void *) { if (pngFile) pngFile.close(); }
static int32_t pngRead(PNGFILE *h, uint8_t *buf, int32_t len) {
  File *f = (File *)h->fHandle;
  return f->read(buf, len);
}
static int32_t pngSeek(PNGFILE *h, int32_t pos) {
  File *f = (File *)h->fHandle;
  return f->seek(pos) ? pos : 0;
}

static int16_t sOffX = 0, sOffY = 0;
static int pngDraw(PNGDRAW *draw) {
  uint16_t line[PANEL_W];
  png.getLineAsRGB565(draw, line, PNG_RGB565_LITTLE_ENDIAN, 0xFFFFFFFF);
  int w = draw->iWidth > PANEL_W ? PANEL_W : draw->iWidth;
  gfx->draw16bitRGBBitmap(sOffX, sOffY + draw->y, line, w, 1);
  return 1;
}

class ImageViewer : public App {
 public:
  const char *name() const override { return "IMG"; }

  void onEnter() override {
    dirty_ = true;
    if (!scanned_) { scan(); scanned_ = true; }
  }

  bool render() override {
    // Auto-advance through the gallery.
    if (count_ > 0 && millis() - lastSwitch_ > 5000) {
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
      tPrint(8, 114, 2, C_PHOS_MID, "CARD");
      tPrint(8, 144, 2, C_PHOS, "FAT32");
      tPrint(8, 168, 2, C_PHOS_MID, "THEN RESET");
    } else if (count_ == 0) {
      header("imgview");
      tFieldFit(8, 34, 2, "PNG", "NONE", C_ALERT);
      tPrint(8, 70, 2, C_PHOS_MID, "COPY .PNG");
      tPrint(8, 92, 2, C_PHOS_MID, "FILES TO");
      tPrint(8, 120, 2, C_PHOS, "/images");
      tPrint(8, 150, 2, C_PHOS_MID, "THEN RESET");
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

  void scan() {
    count_ = 0;
    if (!sdAvailable()) return;
    for (const char *d : kDirs) {
      File dir = SD_MMC.open(d);
      if (!dir || !dir.isDirectory()) continue;
      for (File f = dir.openNextFile(); f && count_ < kMaxFiles; f = dir.openNextFile()) {
        if (f.isDirectory()) continue;
        String n = String(f.path());
        if (n.endsWith(".png") || n.endsWith(".PNG")) {
          snprintf(files_[count_], sizeof(files_[0]), "%s", n.c_str());
          count_++;
        }
      }
      dir.close();
      if (count_ > 0) break;  // prefer /images if it had anything
    }
    Serial.printf("[img] found %d PNG(s)\n", count_);
  }

  void show(const char *path) {
    int rc = png.open(path, pngOpen, pngClose, pngRead, pngSeek, pngDraw);
    if (rc != PNG_SUCCESS) {
      header("imgview");
      tPrint(8, 40, 1, C_ALERT, "decode failed:");
      tPrint(8, 54, 1, C_PHOS_MID, "%s", path);
      tCorners(C_PHOS_DARK);
      tScanlines();
      return;
    }
    // Centre whatever size the image is.
    sOffX = (PANEL_W - png.getWidth()) / 2;
    sOffY = (PANEL_H - png.getHeight()) / 2;
    if (sOffX < 0) sOffX = 0;
    if (sOffY < 0) sOffY = 0;
    png.decode(nullptr, 0);
    png.close();

    // Filename strip along the bottom so you know what you're looking at.
    gfx->fillRect(0, PANEL_H - 16, PANEL_W, 16, C_BLACK);
    const char *base = strrchr(path, '/');
    tPrint(6, PANEL_H - 12, 1, C_PHOS_MID, "%s", base ? base + 1 : path);
    tPrint(PANEL_W - 40, PANEL_H - 12, 1, C_PHOS_DARK, "%d/%d", index_ + 1, count_);
  }
};

App *makeImageViewer() { return new ImageViewer(); }

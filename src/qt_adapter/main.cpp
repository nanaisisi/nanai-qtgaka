#include <QApplication>
#include <QElapsedTimer>
#include <QPainter>
#include <QTimer>
#include <QWidget>

#include <cstdint>
#include <vector>

#include "nanai_qtgaka/core.h"
#include "nanai_qtgaka/shiori_min.h"

namespace {

class QtGakaViewport final : public QWidget {
public:
    explicit QtGakaViewport(QWidget *parent = nullptr)
        : QWidget(parent),
          core_mem_(nqg_ctx_required_bytes() + nqg_ctx_required_align(), 0U) {
        setAttribute(Qt::WA_TranslucentBackground, true);
        setWindowFlags(Qt::FramelessWindowHint | Qt::WindowStaysOnTopHint);
        resize(640, 400);

        nqg_shiori_vtable_t vtable{};
        nqg_shiori_min_init(&shiori_state_, &vtable);

        const std::uintptr_t raw = reinterpret_cast<std::uintptr_t>(core_mem_.data());
        const std::size_t align = nqg_ctx_required_align();
        const std::uintptr_t aligned = (raw + (align - 1U)) & ~(align - 1U);

        if (nqg_init(reinterpret_cast<void *>(aligned), nqg_ctx_required_bytes(), &vtable, &ctx_) == NQG_OK) {
            timer_.start();
            nqg_telemetry_snapshot_t snap{};
            snap.monotonic_ms = static_cast<std::uint64_t>(timer_.elapsed());
            (void)nqg_start(ctx_, &snap);
        }

        connect(&tick_timer_, &QTimer::timeout, this, &QtGakaViewport::onTick);
        tick_timer_.start(16);
    }

    ~QtGakaViewport() override {
        if (ctx_ != nullptr) {
            (void)nqg_shutdown(ctx_);
        }
    }

protected:
    void paintEvent(QPaintEvent *) override {
        if (ctx_ == nullptr) {
            return;
        }
        const nqg_draw_list_t *list = nullptr;
        if (nqg_get_draw_list(ctx_, &list) != NQG_OK || list == nullptr) {
            return;
        }

        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing, true);

        for (std::uint32_t i = 0; i < list->cmd_count; ++i) {
            const nqg_draw_cmd_t &cmd = list->cmds[i];
            if (cmd.kind == NQG_DRAW_CLEAR_SAFE) {
                p.fillRect(rect(), Qt::transparent);
            } else if (cmd.kind == NQG_DRAW_SURFACE) {
                p.setBrush(QColor(37, 99, 235, 220));
                p.setPen(Qt::white);
                p.drawRoundedRect(cmd.x, cmd.y, 180, 240, 16, 16);
                p.drawText(cmd.x + 20, cmd.y + 40, QString("surface %1").arg(cmd.surface_id));
            } else if (cmd.kind == NQG_DRAW_BALLOON_TEXT) {
                const QString text = QString::fromUtf8(
                    reinterpret_cast<const char *>(list->text_pool + cmd.text_offset),
                    static_cast<int>(cmd.text_len));
                p.setBrush(QColor(255, 255, 255, 240));
                p.setPen(Qt::black);
                p.drawRoundedRect(cmd.x, cmd.y, 320, 96, 10, 10);
                p.drawText(QRect(cmd.x + 12, cmd.y + 12, 296, 72), Qt::TextWordWrap, text);
            }
        }
    }

private:
    void onTick() {
        if (ctx_ == nullptr) {
            return;
        }
        nqg_telemetry_snapshot_t snap{};
        snap.monotonic_ms = static_cast<std::uint64_t>(timer_.elapsed());
        (void)nqg_step_tick(ctx_, &snap);
        update();
    }

    std::vector<std::uint8_t> core_mem_;
    nqg_shiori_min_state_t shiori_state_{};
    nqg_ctx_t *ctx_ = nullptr;
    QElapsedTimer timer_;
    QTimer tick_timer_;
};

} // namespace

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    QtGakaViewport viewport;
    viewport.show();
    return app.exec();
}

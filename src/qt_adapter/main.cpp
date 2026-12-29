#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPoint>
#include <QResizeEvent>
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
        setWindowTitle(QStringLiteral("nanai-qtgaka"));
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
            nqg_telemetry_snapshot_t snap = makeTelemetrySnapshot();
            (void)nqg_start(ctx_, &snap);
            pushViewportSize(width(), height());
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
                p.drawText(
                    QRect(cmd.x + 16, cmd.y + 184, 148, 44),
                    Qt::TextWordWrap,
                    QStringLiteral("Click / DblClick\nDrag / Right-click / Esc"));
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

    void resizeEvent(QResizeEvent *event) override {
        QWidget::resizeEvent(event);
        pushViewportSize(event->size().width(), event->size().height());
    }

    void mousePressEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton) {
            dragging_ = true;
            drag_moved_ = false;
            drag_origin_global_ = event->globalPosition().toPoint();
            window_origin_ = frameGeometry().topLeft();
            event->accept();
            return;
        }
        QWidget::mousePressEvent(event);
    }

    void mouseMoveEvent(QMouseEvent *event) override {
        if (dragging_ && (event->buttons() & Qt::LeftButton)) {
            const QPoint delta = event->globalPosition().toPoint() - drag_origin_global_;
            if (delta.manhattanLength() >= 4) {
                drag_moved_ = true;
                move(window_origin_ + delta);
            }
            event->accept();
            return;
        }
        QWidget::mouseMoveEvent(event);
    }

    void mouseReleaseEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton && dragging_) {
            const bool was_click = !drag_moved_;
            dragging_ = false;
            drag_moved_ = false;
            if (was_click && ctx_ != nullptr) {
                nqg_input_event_t ev{};
                ev.kind = NQG_INPUT_TAP;
                ev.x = static_cast<std::int32_t>(event->position().x());
                ev.y = static_cast<std::int32_t>(event->position().y());
                ev.scope_id = 0U;
                (void)nqg_push_input(ctx_, &ev);
            }
            event->accept();
            return;
        }
        QWidget::mouseReleaseEvent(event);
    }

    void mouseDoubleClickEvent(QMouseEvent *event) override {
        if (event->button() == Qt::LeftButton && ctx_ != nullptr) {
            nqg_input_event_t ev{};
            ev.kind = NQG_INPUT_DOUBLE_TAP;
            ev.x = static_cast<std::int32_t>(event->position().x());
            ev.y = static_cast<std::int32_t>(event->position().y());
            ev.scope_id = 0U;
            (void)nqg_push_input(ctx_, &ev);
            event->accept();
            return;
        }
        QWidget::mouseDoubleClickEvent(event);
    }

    void contextMenuEvent(QContextMenuEvent *event) override {
        QMenu menu(this);
        QAction *speedAction = menu.addAction(QStringLiteral("Simulate Speed Delta (+10 m/s)"));
        QAction *quitAction = menu.addAction(QStringLiteral("Quit (Esc)"));
        QAction *chosen = menu.exec(event->globalPos());
        if (chosen == speedAction) {
            sim_speed_mm_per_s_ += 10000;
            sim_speed_valid_ = true;
        } else if (chosen == quitAction) {
            QApplication::quit();
        }
    }

    void keyPressEvent(QKeyEvent *event) override {
        if (event->key() == Qt::Key_Escape) {
            QApplication::quit();
            return;
        }
        QWidget::keyPressEvent(event);
    }

private:
    nqg_telemetry_snapshot_t makeTelemetrySnapshot() const {
        nqg_telemetry_snapshot_t snap{};
        snap.monotonic_ms = static_cast<std::uint64_t>(timer_.elapsed());
        if (sim_speed_valid_) {
            snap.speed_mm_per_s = sim_speed_mm_per_s_;
            snap.valid_mask = NQG_TELEMETRY_VALID_SPEED;
        }
        return snap;
    }

    void pushViewportSize(int w, int h) {
        if (ctx_ == nullptr || w <= 0 || h <= 0) {
            return;
        }
        nqg_input_event_t ev{};
        ev.kind = NQG_INPUT_VIEWPORT_RESIZE;
        ev.x = static_cast<std::int32_t>(w);
        ev.y = static_cast<std::int32_t>(h);
        ev.scope_id = 0U;
        (void)nqg_push_input(ctx_, &ev);
    }

    void onTick() {
        if (ctx_ == nullptr) {
            return;
        }
        const nqg_telemetry_snapshot_t snap = makeTelemetrySnapshot();
        (void)nqg_step_tick(ctx_, &snap);
        update();
    }

    std::vector<std::uint8_t> core_mem_;
    nqg_shiori_min_state_t shiori_state_{};
    nqg_ctx_t *ctx_ = nullptr;
    QElapsedTimer timer_;
    QTimer tick_timer_;
    bool dragging_ = false;
    bool drag_moved_ = false;
    QPoint drag_origin_global_;
    QPoint window_origin_;
    std::int32_t sim_speed_mm_per_s_ = 0;
    bool sim_speed_valid_ = false;
};

} // namespace

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    QtGakaViewport viewport;
    viewport.show();
    return app.exec();
}

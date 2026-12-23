#include "chipo_buddy.h"

#include "chipo_fonts.h"

#include <cstdio>
#include <cstring>

namespace {
constexpr uint32_t kTickMs = 250;
constexpr uint32_t kPeekMs = 6000;
constexpr uint32_t kRingEveryMs = 4000;
constexpr int kRingMaxPlays = 8;
constexpr int kMaxAlarmSnoozes = 3;
constexpr int kSnoozeMinutes = 9;
constexpr uint32_t kAmber = 0xFF9A2E;
constexpr uint32_t kGreen = 0x5CFF8A;
constexpr uint32_t kCyan = 0x59D8FF;
constexpr uint32_t kRed = 0xFF4A3D;

// MM:SS below one hour, HH:MM from one hour up (the footer says which).
void Digits(uint32_t ms, char out[4], bool* hours) {
    uint32_t total = ms / 1000u;
    *hours = total >= 3600u;
    uint32_t a, b;
    if (*hours) {
        a = total / 3600u;
        b = (total / 60u) % 60u;
        if (a > 99) a = 99;
    } else {
        a = total / 60u;
        b = total % 60u;
    }
    out[0] = static_cast<char>('0' + a / 10);
    out[1] = static_cast<char>('0' + a % 10);
    out[2] = static_cast<char>('0' + b / 10);
    out[3] = static_cast<char>('0' + b % 10);
}
}  // namespace

ChipoBuddy::ChipoBuddy() = default;
ChipoBuddy::~ChipoBuddy() { Stop(); }

uint32_t ChipoBuddy::Now() const { return hooks_.clock ? hooks_.clock() : lv_tick_get(); }

bool ChipoBuddy::WallNow(BuddyWallTime* out) const {
    *out = BuddyWallTime{};
    return hooks_.wall_time && hooks_.wall_time(out) && out->valid;
}

bool ChipoBuddy::Start(lv_obj_t* parent, Hooks hooks, const lv_font_t* font) {
    if (running_) return true;
    hooks_ = std::move(hooks);
    if (!font) font = &chipo_font_36;
    if (!view_.Create(parent, font)) return false;
    view_.SetTouchCallback([this](bool long_press) { OnTouch(long_press); });
    timer_ = lv_timer_create(TimerCallback, kTickMs, this);
    if (!timer_) {
        view_.Destroy();
        return false;
    }
    running_ = true;
    last_engine_ms_ = Now();
    saved_alarm_ = hooks_.load_alarm ? hooks_.load_alarm() : -1;
    if (saved_alarm_ >= 0 && saved_alarm_ < 24 * 60) engine_.SetAlarm(saved_alarm_ / 60, saved_alarm_ % 60);
    else saved_alarm_ = -1;
    return true;
}

void ChipoBuddy::Stop() {
    if (timer_) lv_timer_delete(timer_);
    timer_ = nullptr;
    view_.Destroy();
    running_ = false;
    bedtime_ = false;
    ring_ = Ring::None;
    peeking_ = false;
}

void ChipoBuddy::TimerCallback(lv_timer_t* timer) {
    auto* self = static_cast<ChipoBuddy*>(lv_timer_get_user_data(timer));
    if (self) self->Step(self->Now());
}

bool ChipoBuddy::Chime(const char* clip) { return hooks_.play_clip && hooks_.play_clip(clip); }

void ChipoBuddy::Note(const char* text) {
    if (hooks_.notify) hooks_.notify(text);
}

void ChipoBuddy::Peek(uint32_t ms) {
    peeking_ = true;
    peek_until_ = Now() + ms;
}

// Keeps the stored alarm equal to the one that is set (flash is written only when it changes).
void ChipoBuddy::SaveAlarm() {
    const int now = engine_.alarm_set() ? engine_.alarm_hour() * 60 + engine_.alarm_minute() : -1;
    if (now == saved_alarm_) return;
    saved_alarm_ = now;
    if (hooks_.save_alarm) hooks_.save_alarm(now);
}

void ChipoBuddy::StopAll() {
    if (!running_) return;
    engine_.CancelCountdowns();
    engine_.ResetStopwatch();
    if (ring_ != Ring::None) StopRinging(false);
    peeking_ = false;
    clock_on_ = false;
    SetMenuClock(false);
}

void ChipoBuddy::StartRinging(Ring kind, const char* text) {
    ring_ = kind;
    ring_started_ = Now();
    next_sound_ = ring_started_;
    ring_plays_ = 0;
    std::snprintf(ring_text_, sizeof ring_text_, "%s", text);
    Note(text);
}

void ChipoBuddy::StopRinging(bool snooze) {
    const Ring was = ring_;
    ring_ = Ring::None;
    peeking_ = false;
    if (was == Ring::Alarm) {
        if (snooze) {
            BuddyWallTime w;
            if (WallNow(&w)) {
                int total = w.hour * 60 + w.minute + kSnoozeMinutes;
                engine_.SetAlarm((total / 60) % 24, total % 60);
            }
            Note("Alarma pospuesta 9 min");
        } else {
            alarm_snoozes_ = 0;
            if (bedtime_) LeaveBedtime();  // good morning
            Scene("morning");
        }
    }
}

void ChipoBuddy::SetDeskClock(bool on, int side) {
    if (!running_) return;
    lying_side_ = on ? (side > 0 ? 1 : -1) : 0;
    ApplyDeskClock();
}

void ChipoBuddy::SetMenuClock(bool on) {
    if (!running_ || on == menu_clock_) return;
    menu_clock_ = on;
    ApplyDeskClock();
}

void ChipoBuddy::ApplyDeskClock() {
    desk_clock_ = menu_clock_ || lying_side_ != 0;
    if (!desk_clock_ && !bedtime_ && ring_ == Ring::None && !peeking_) {
        view_.Hide();          // the digits switch off still turned, as they were read...
        view_.SetRotation(0);  // ...and the view goes upright once they are gone
        return;
    }
    view_.SetRotation(lying_side_ == 0 ? 0 : (lying_side_ > 0 ? 2 : 1));
}

void ChipoBuddy::EnterBedtime() {
    bedtime_ = true;
    peeking_ = false;
    Scene("night");
}

void ChipoBuddy::LeaveBedtime() {
    bedtime_ = false;
    peeking_ = false;
    view_.Hide();
}

bool ChipoBuddy::PomodoroProgress(float* remaining_fraction, bool* work) const {
    if (!running_) return false;
    const PomodoroPhase phase = engine_.pomodoro_phase();
    if (phase == PomodoroPhase::Off) return false;
    const uint32_t total = phase == PomodoroPhase::Work ? BuddyEngine::kWorkMs
                         : phase == PomodoroPhase::Break ? BuddyEngine::kBreakMs : BuddyEngine::kLongBreakMs;
    const uint32_t left = engine_.PomodoroRemainingMs(Now());
    if (remaining_fraction) *remaining_fraction = total ? static_cast<float>(left) / static_cast<float>(total) : 0.0f;
    if (work) *work = phase == PomodoroPhase::Work;
    return true;
}

void ChipoBuddy::OnTouch(bool long_press) {
    if (ring_ != Ring::None) {
        const bool snooze = ring_ == Ring::Alarm && alarm_snoozes_ < kMaxAlarmSnoozes && !long_press;
        if (snooze) ++alarm_snoozes_;
        StopRinging(snooze);
        return;
    }
    if (long_press && bedtime_) {
        LeaveBedtime();
        Scene("morning");
        return;
    }
    if (menu_clock_ && !bedtime_ && !long_press) {  // a tap closes the clock chosen in the menu
        peeking_ = false;
        SetMenuClock(false);
        return;
    }
    // A short tap closes a peek of a countdown.
    if (peeking_ && !bedtime_ && !desk_clock_) {
        peeking_ = false;
        view_.Hide();
    }
}

bool ChipoBuddy::OnVoiceText(const char* text) {
    if (!running_) return false;
    const BuddyCommand cmd = ParseBuddyCommand(text);
    if (cmd.intent == BuddyIntent::None) return false;
    clock_on_ = false;
    return Handle(cmd);
}

bool ChipoBuddy::Handle(const BuddyCommand& cmd) {
    const uint32_t now = Now();
    char buf[48];
    switch (cmd.intent) {
    case BuddyIntent::SetTimer: {
        engine_.StartTimer(cmd.seconds, now);
        // unsigned (not uint32_t) for printf: on the ESP32 uint32_t is `unsigned long`.
        const unsigned hours = static_cast<unsigned>(cmd.seconds / 3600u);
        const unsigned mins = static_cast<unsigned>((cmd.seconds / 60u) % 60u);
        const unsigned secs = static_cast<unsigned>(cmd.seconds % 60u);
        if (hours > 0) std::snprintf(buf, sizeof buf, "Temporizador: %u h %u min", hours, mins);
        else if (secs == 0) std::snprintf(buf, sizeof buf, "Temporizador: %u min", mins);
        else std::snprintf(buf, sizeof buf, "Temporizador: %u min %u s", mins, secs);
        Note(buf);
        Peek(kPeekMs);
        return Chime();
    }
    case BuddyIntent::Pomodoro:
        engine_.StartPomodoro(now);
        Note("Pomodoro: 25 min de concentración");
        Peek(kPeekMs);
        return Chime();
    case BuddyIntent::StopwatchStart:
        engine_.StartStopwatch(now);
        Note("Cronómetro en marcha");
        Peek(kPeekMs);
        return Chime();
    case BuddyIntent::StopwatchStop:
        if (!engine_.stopwatch_running()) return false;
        engine_.StopStopwatch(now);
        Peek(kPeekMs * 2);
        return Chime();
    case BuddyIntent::CancelTimers:
        // "Cancel": the countdowns; with none running, the stopwatch (it used to stay on the screen for good).
        if (!engine_.timer_active() && engine_.pomodoro_phase() == PomodoroPhase::Off) engine_.ResetStopwatch();
        engine_.CancelCountdowns();
        if (ring_ == Ring::Timer || ring_ == Ring::Pomodoro) StopRinging(false);
        if (!engine_.stopwatch_running()) peeking_ = false;
        Note("Cancelado");
        return Chime();
    case BuddyIntent::TimeLeft: {
        uint32_t v;
        if (engine_.Best(now, &v) == BuddyShow::Nothing) return false;  // nothing running: the assistant answers
        Peek(kPeekMs);
        return Chime();
    }
    case BuddyIntent::SetAlarm:
        engine_.SetAlarm(cmd.hour, cmd.minute);
        alarm_snoozes_ = 0;
        std::snprintf(buf, sizeof buf, "Alarma a las %d:%02d %s", cmd.hour % 12 == 0 ? 12 : cmd.hour % 12, cmd.minute, cmd.hour >= 12 ? "PM" : "AM");
        Note(buf);
        return Chime();
    case BuddyIntent::CancelAlarm:
        if (!engine_.alarm_set()) return false;
        engine_.CancelAlarm();
        Note("Alarma cancelada");
        return Chime();
    case BuddyIntent::Bedtime:
        if (hooks_.in_drive && hooks_.in_drive()) return false;
        if (bedtime_) return false;
        EnterBedtime();
        Note("Buenas noches");
        return Chime();
    case BuddyIntent::Wake:
        if (!bedtime_) return false;  // an ordinary "buenos días": the assistant greets
        LeaveBedtime();
        Scene("morning");
        Note("Buenos días");
        return Chime();
    case BuddyIntent::AskTime:
        Peek(kPeekMs);  // the assistant tells the time by voice; the clock shows it
        clock_on_ = true;
        clock_until_ = now + kPeekMs;
        return false;
    case BuddyIntent::Dismiss:
        if (ring_ == Ring::None) return false;
        StopRinging(false);
        return Chime();
    case BuddyIntent::None:
        break;
    }
    return false;
}

void ChipoBuddy::Step(uint32_t now_ms) {
    if (!running_) return;
    BuddyWallTime wall;
    WallNow(&wall);
    const BuddyEvents ev = engine_.Update(now_ms, wall);
    for (int i = 0; i < ev.count; ++i) {
        switch (ev.kind[i]) {
        case BuddyEventKind::TimerDone: StartRinging(Ring::Timer, "Temporizador terminado"); break;
        case BuddyEventKind::AlarmRing:
            if (ring_ == Ring::None) StartRinging(Ring::Alarm, "Alarma");
            break;
        case BuddyEventKind::PomodoroBreak:
            Note("Pomodoro: descanso de 5 min");
            Chime("buddy_timer_done");
            Peek(kPeekMs);
            break;
        case BuddyEventKind::PomodoroLongBreak:
            Note("Pomodoro: descanso largo de 15 min");
            Chime("buddy_timer_done");
            Peek(kPeekMs);
            break;
        case BuddyEventKind::PomodoroWork:
            Note("Pomodoro: a concentrarse");
            Chime("buddy_chime");
            Peek(kPeekMs);
            break;
        }
    }

    if (ring_ != Ring::None) {
        const bool busy = hooks_.assistant_busy && hooks_.assistant_busy();
        if (BuddyReached(now_ms, next_sound_)) {
            if (ring_plays_ >= kRingMaxPlays) {
                // Nobody came: a timer just ends; the alarm snoozes a few times.
                const bool again = ring_ == Ring::Alarm && alarm_snoozes_ < kMaxAlarmSnoozes;
                if (again) ++alarm_snoozes_;
                StopRinging(again);
            } else {
                if (!busy) Chime(ring_ == Ring::Alarm ? "buddy_alarm" : "buddy_timer_done");
                ++ring_plays_;
                next_sound_ = now_ms + kRingEveryMs;
            }
        }
    }
    // Keep the countdown visible for its entire duration. A tilt/desk-clock update must not
    // let the temporary peek timeout hide an active timer; once it finishes, TimerDone takes over.
    const bool counting = engine_.timer_active() || engine_.pomodoro_phase() != PomodoroPhase::Off || engine_.stopwatch_running();
    if (peeking_ && counting && ring_ == Ring::None) {
        peek_until_ = now_ms + kPeekMs;
    }
    if (peeking_ && BuddyReached(now_ms, peek_until_) && ring_ == Ring::None && !counting) {
        peeking_ = false;
        if (!bedtime_ && !desk_clock_) view_.Hide();
    }
    SaveAlarm();
    Render(now_ms);
}

void ChipoBuddy::Render(uint32_t now_ms) {
    BuddyScreen s;
    BuddyWallTime wall;
    const bool have_wall = WallNow(&wall);
    const bool blink = (now_ms / 500u) % 2u == 0;
    auto wall_digits = [&](bool dim) {
        if (have_wall) {
            const int h12 = wall.hour % 12 == 0 ? 12 : wall.hour % 12;  // 12-hour clock with AM / PM
            s.digits[0] = h12 >= 10 ? '1' : ' ';
            s.digits[1] = static_cast<char>('0' + h12 % 10);
            s.meridiem = wall.hour >= 12 ? 1 : 0;
            s.digits[2] = static_cast<char>('0' + wall.minute / 10);
            s.digits[3] = static_cast<char>('0' + wall.minute % 10);
            s.colon = dim ? true : (wall.second % 2 == 0);
        } else {
            for (char& c : s.digits) c = ' ';
            s.colon = false;
        }
    };

    if (ring_ != Ring::None) {
        if (ring_ == Ring::Alarm) {
            wall_digits(false);
            s.colon = blink;
            s.caption = "DESPIERTA";
            s.footer = "Toca para posponer 9 min";
        } else {
            for (char& c : s.digits) c = blink ? '0' : ' ';
            s.colon = blink;
            s.caption = ring_text_;
            s.footer = "Toca o di \"para\"";
        }
        s.color = kRed;
        view_.Show(s);
        return;
    }
    if (peeking_) {
        uint32_t v = 0;
        const BuddyShow what = ShowingClock(now_ms) ? BuddyShow::Nothing : engine_.Best(now_ms, &v);
        if (what == BuddyShow::Nothing) {
            wall_digits(false);
            s.caption = "HORA";
            s.color = kAmber;
        } else {
            bool hours = false;
            Digits(v, s.digits, &hours);
            s.colon = true;
            s.color = kAmber;
            if (what == BuddyShow::Pomodoro) {
                const PomodoroPhase ph = engine_.pomodoro_phase();
                if (ph == PomodoroPhase::Work) {
                    std::snprintf(caption_, sizeof caption_, "CONCENTRACIÓN %d/4", engine_.pomodoro_cycle());
                    s.color = kAmber;
                } else {
                    std::snprintf(caption_, sizeof caption_, "%s", ph == PomodoroPhase::LongBreak ? "DESCANSO LARGO" : "DESCANSO");
                    s.color = kGreen;
                }
                s.caption = caption_;
            } else if (what == BuddyShow::Timer) {
                s.caption = "TEMPORIZADOR";
                s.color = kCyan;
            } else {
                s.caption = "CRONÓMETRO";
                s.color = kGreen;
            }
            uint32_t total = 0;
            if (what == BuddyShow::Timer) total = engine_.timer_total_ms();
            else if (what == BuddyShow::Pomodoro) {
                const PomodoroPhase ph = engine_.pomodoro_phase();
                total = ph == PomodoroPhase::Work ? BuddyEngine::kWorkMs
                      : ph == PomodoroPhase::Break ? BuddyEngine::kBreakMs : BuddyEngine::kLongBreakMs;
            }
            if (total > 0) s.progress = static_cast<int>((static_cast<uint64_t>(v) * ChipoBuddyView::kProgressBlocks + total - 1) / total);
            s.footer = hours ? "horas : minutos" : "";
        }
        view_.Show(s);
        return;
    }
    if (desk_clock_) {
        wall_digits(false);
        s.color = bedtime_ ? 0xC8641A : kAmber;
        s.brightness = bedtime_ ? 90 : 230;
        view_.Show(s);
        return;
    }
    if (bedtime_) {
        wall_digits(true);
        s.color = 0xC8641A;  // deep amber
        s.brightness = 100;  // dim: it is on the bedside table
        s.caption = "";
        if (engine_.alarm_set()) {
            std::snprintf(footer_, sizeof footer_, "Alarma %d:%02d %s", engine_.alarm_hour() % 12 == 0 ? 12 : engine_.alarm_hour() % 12,
                          engine_.alarm_minute(), engine_.alarm_hour() >= 12 ? "PM" : "AM");
            s.footer = footer_;
        } else {
            s.footer = have_wall ? "" : "Sin hora (falta Wi-Fi)";
        }
        view_.Show(s);
        return;
    }
    if (view_.IsShown()) view_.Hide();
}

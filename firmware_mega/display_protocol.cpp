#include "display_protocol.h"

#include <stdio.h>
#include <string.h>

namespace mega {
namespace {

bool is_digit(char ch) { return ch >= '0' && ch <= '9'; }
bool is_upper(char ch) { return ch >= 'A' && ch <= 'Z'; }

bool seconds(const char* field, uint16_t maximum, uint16_t& value) {
  uint16_t parsed = 0;
  for (; *field; ++field) {
    if (!is_digit(*field)) return false;
    parsed = 10 * parsed + (*field - '0');
    if (parsed > maximum) return false;
  }
  value = parsed;
  return parsed != 0;
}

bool parse(const char* line, View& view) {
  if (strncmp(line, "STATE,", 6) == 0) {
    static const struct { const char* name; ViewKind kind; } states[] = {
      {"LOCKED", ViewKind::LOCKED}, {"UNPROVISIONED", ViewKind::UNPROVISIONED},
      {"CONFIRM", ViewKind::CONFIRM}, {"PROCESSING", ViewKind::PROCESSING},
      {"SUCCESS", ViewKind::SUCCESS}, {"CONFIG", ViewKind::CONFIG},
      {"CONFIRM_CONFIG", ViewKind::CONFIRM_CONFIG},
    };
    for (const auto& state : states) {
      if (strcmp(line + 6, state.name) == 0) {
        view.kind = state.kind;
        return true;
      }
    }
    return false;
  }
  if (strncmp(line, "PIN,", 4) == 0) {
    const char* pin = line + 4;
    if (strlen(pin) != 3 || pin[0] < '0' || pin[0] > '3'
        || pin[1] != ',' || !is_digit(pin[2])) return false;
    view.kind = ViewKind::PIN;
    view.value = pin[0] - '0';
    view.digit = pin[2] - '0';
    return true;
  }
  if (strncmp(line, "TOTP,", 5) == 0) {
    const char* otp = line + 5;
    if (strspn(otp, "0123456789") != 6 || otp[6] != ','
        || !seconds(otp + 7, 30, view.value)) return false;
    view.kind = ViewKind::TOTP;
    memcpy(view.text, otp, 6);
    return true;
  }
  if (strncmp(line, "BLOCK,", 6) == 0 && seconds(line + 6, 300, view.value)) {
    view.kind = ViewKind::BLOCK;
    return true;
  }
  if (strncmp(line, "ERR,", 4) == 0) {
    const char* reason = line + 4;
    if (!is_upper(*reason)) return false;
    for (uint8_t i = 0; reason[i]; ++i) {
      const char ch = reason[i];
      if (!is_upper(ch) && !is_digit(ch) && ch != '_') return false;
      if (i < LCD_COLS) view.text[i] = ch;
    }
    view.kind = ViewKind::ERROR;
    return true;
  }
  return false;
}

void row(char (&line)[LCD_COLS + 1], const char* text) {
  for (uint8_t col = 0; col < LCD_COLS; ++col) {
    line[col] = *text ? *text++ : ' ';
  }
  line[LCD_COLS] = '\0';
}

}  // namespace

bool DisplayParser::push(uint8_t byte, View& view) {
  if (byte == '\n') {
    View parsed = {};
    line_[length_] = '\0';
    const bool valid = !bad_frame_ && parse(line_, parsed);
    length_ = 0;
    bad_frame_ = false;
    saw_cr_ = false;
    if (valid) view = parsed;
    return valid;
  }
  if (saw_cr_) bad_frame_ = true;
  if (byte == '\r') {
    saw_cr_ = true;
  } else if (byte < 33 || byte > 126 || length_ == MAX_DISPLAY_LINE) {
    bad_frame_ = true;
  } else if (!bad_frame_) {
    line_[length_++] = static_cast<char>(byte);
  }
  return false;
}

void DisplayLink::begin(uint32_t now_ms) {
  latest_ = {};
  last_frame_ms_ = now_ms;
}

void DisplayLink::accept(const View& view, uint32_t now_ms) {
  if (view.kind == ViewKind::TOTP) {
    const bool same_code = latest_.kind == ViewKind::TOTP
        && now_ms - last_frame_ms_ < DISPLAY_TIMEOUT_MS
        && strcmp(view.text, latest_.text) == 0;
    const uint32_t elapsed_ms = now_ms - totp_start_ms_;
    const uint32_t duration_ms = 1000UL * view.value;
    if (same_code && (elapsed_ms < totp_duration_ms_ || view.value <= latest_.value)) {
      // El heartbeat del mismo intervalo puede acortar el plazo.
      if (elapsed_ms < totp_duration_ms_ && duration_ms < totp_duration_ms_ - elapsed_ms) {
        totp_duration_ms_ = elapsed_ms + duration_ms;
      }
      if (view.value < latest_.value) latest_.value = view.value;
      last_frame_ms_ = now_ms;
      return;
    }
    totp_start_ms_ = now_ms;
    totp_duration_ms_ = duration_ms;
  }
  latest_ = view;
  last_frame_ms_ = now_ms;
}

View DisplayLink::current(uint32_t now_ms) {
  const uint32_t link_age_ms = now_ms - last_frame_ms_;
  if (link_age_ms >= DISPLAY_TIMEOUT_MS) latest_ = {ViewKind::LINK_LOST, 0, 0, {}};
  View view = latest_;
  if (view.kind == ViewKind::TOTP) {
    const uint32_t age_ms = now_ms - totp_start_ms_;
    if (age_ms >= totp_duration_ms_) {
      totp_duration_ms_ = 0;
      return {ViewKind::EXPIRED, 0, 0, {}};
    }
    view.value = (totp_duration_ms_ - age_ms + 999) / 1000;
  } else if (view.kind == ViewKind::BLOCK) {
    const uint16_t elapsed_s = link_age_ms / 1000;
    view.value = view.value > elapsed_s ? view.value - elapsed_s : 1;
  }
  return view;
}

DisplayOutput render(const View& view) {
  DisplayOutput output = {};
  const char* first = "";
  const char* second = "";
  char first_buffer[LCD_COLS + 1];
  char second_buffer[LCD_COLS + 1];
  switch (view.kind) {
    case ViewKind::WAITING: first = "TOKEN HSM"; second = "Esperando ESP32"; break;
    case ViewKind::LINK_LOST: first = "SIN COMUNICACION"; second = "Revisar ESP32"; break;
    case ViewKind::EXPIRED: break;
    case ViewKind::LOCKED: first = "TOKEN BLOQUEADO"; second = "Pulse encoder"; break;
    case ViewKind::UNPROVISIONED: first = "SIN CONFIGURAR"; second = "Modo config"; break;
    case ViewKind::PIN:
      first = "Ingrese PIN";
      for (uint8_t i = 0; i < 4; ++i) {
        second_buffer[i] = i < view.value ? '*' : '_';
      }
      second_buffer[view.value] = '0' + view.digit;
      second_buffer[4] = '\0';
      second = second_buffer;
      break;
    case ViewKind::TOTP:
      snprintf(first_buffer, sizeof(first_buffer), "TOTP: %.6s", view.text);
      snprintf(second_buffer, sizeof(second_buffer), "Expira: %02u s", static_cast<unsigned>(view.value));
      first = first_buffer;
      second = second_buffer;
      output.pattern = Pattern::BAR;
      output.columns = (8 * view.value + 29) / 30;
      break;
    case ViewKind::CONFIRM:
      first = "Confirmar HMAC?"; second = "Pulse confirmar"; output.pattern = Pattern::WAIT;
      break;
    case ViewKind::PROCESSING:
      first = "Procesando"; second = "Espere"; output.pattern = Pattern::WAIT;
      break;
    case ViewKind::SUCCESS:
      first = "Autenticado"; second = "Operacion OK"; output.pattern = Pattern::CHECK;
      break;
    case ViewKind::CONFIG: first = "CONFIGURACION"; second = "Esperando PC"; break;
    case ViewKind::CONFIRM_CONFIG:
      first = "Confirmar config"; second = "Pulse confirmar"; output.pattern = Pattern::WAIT;
      break;
    case ViewKind::BLOCK:
      first = "BLOQUEADO";
      snprintf(second_buffer, sizeof(second_buffer), "Espere: %u s", static_cast<unsigned>(view.value));
      second = second_buffer;
      output.pattern = Pattern::BLOCK;
      break;
    case ViewKind::ERROR: first = "ERROR"; second = view.text; break;
  }
  row(output.lines[0], first);
  row(output.lines[1], second);
  return output;
}

}  // namespace mega

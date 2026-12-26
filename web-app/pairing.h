#ifndef FREETVBOX_WEB_PAIRING_H
#define FREETVBOX_WEB_PAIRING_H

#define PAIRING_PIN_DIGITS 6
#define PAIRING_TOKEN_HEX 64
#ifndef PAIRING_PIN_SECONDS
#define PAIRING_PIN_SECONDS 120
#endif
#define PAIRING_ATTEMPTS 5
#ifndef PAIRING_ATTEMPT_WINDOW_SECONDS
#define PAIRING_ATTEMPT_WINDOW_SECONDS 300
#endif

enum pairing_result {
  PAIRING_OK,
  PAIRING_TOO_SOON,
  PAIRING_LOCKED,
  PAIRING_NO_PIN,
  PAIRING_WRONG_PIN,
  PAIRING_FAILED,
};

int pairing_init(const char *data_dir);
enum pairing_result pairing_start(char pin[PAIRING_PIN_DIGITS + 1]);
enum pairing_result pairing_invite(char pin[PAIRING_PIN_DIGITS + 1], int *replaced_tv_pin);
enum pairing_result pairing_redeem(const char *pin, const char *label,
  char token[PAIRING_TOKEN_HEX + 1], int *retry_after_seconds);
int pairing_token_valid(const char *token);
int pairing_new_token(const char *label, char token[PAIRING_TOKEN_HEX + 1]);
int pairing_forget(const char *token);
int pairing_forget_all(void);
int pairing_list(void);

#endif

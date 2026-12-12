// 確認（YES / NO）
//
// いま出ている画面の上に重ねて出す。後ろのページは暗くして、押せなくする。出せるのは 1 つだけ。
// YES / NO は、1 回押したら、閉じるまで押せない（続けて押しても、2 回呼ばない）。
// ここの関数は、LVGL の排他を取った中（または LVGL のタスクの中）から呼ぶこと。
#ifndef GAMMA_TURRET_P4X_FW__UI_DIALOG_HPP_
#define GAMMA_TURRET_P4X_FW__UI_DIALOG_HPP_

#include <cstddef>
#include <functional>

// title は題の帯の文字。line1 は主の色、line2 は警告の色で、大きく出す。
// lines は、「SAVE CHANGES」の下に並べる行（無ければ 0 個。文字列は中に写す）。
// 出ている確認があれば、閉じてから出す
void ShowConfirm(
  const char * title, const char * line1, const char * line2, const char * const * lines, size_t line_count,
  std::function<void()> on_yes, std::function<void()> on_no);

// 閉じる。口は呼ばない。出ていなければ、何もしない
void CloseConfirm();

#endif  // GAMMA_TURRET_P4X_FW__UI_DIALOG_HPP_

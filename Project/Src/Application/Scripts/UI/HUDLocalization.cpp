#include "Application/Scripts/UI/HUDLocalization.h"

#include <cstring>

namespace Game::UI
{
    namespace
    {
        GameLanguage g_language = GameLanguage::Japanese;

        struct LocPair
        {
            const char* ja;
            const char* en;
        };

        // Indexed strictly by TextId enum order
        constexpr LocPair kTable[static_cast<std::size_t>(TextId::Count)] =
        {
            // Title Screen
            { "チュートリアル",              "TUTORIAL" },
            { "ゲーム開始",                  "START GAME" },
            { "ゲーム開始",                  "START GAME" },
            { "EX ボス戦",                   "EX BOSS" },
            { "設定",                        "SETTINGS" },
            { "終了",                        "EXIT" },
            { "チュートリアルクリアで解放",    "Clear Tutorial to unlock" },
            { "ベスト",                      "BEST" },
            { "記録なし",                    "NO RECORD" },
            { "読み込み中",                  "LOADING" },
            { "W/S 選択   ENTER 決定",       "W/S Select   ENTER Confirm" },
            { "W/S 選択   ENTER 決定   TAB エディタ", "W/S Select   ENTER Confirm   TAB Editor" },

            // Combat HUD
            { "重撃",                        "HEAVY" },
            { "連撃",                        "SPEED" },
            { "READY",                       "READY" },
            { "落下",                        "PLUNGE" },
            { "カウンター!",                 "COUNTER!" },
            { "ブレイク!",                   "BREAK!" },
            { "コア露出",                    "CORE OPEN" },
            { "激昂",                        "ENRAGED" },
            { "次へ",                        "NEXT" },
            { "残り",                        "LEFT" },

            // Compact Control Hints
            { "攻撃",                        "Attack" },
            { "回避",                        "Evade" },
            { "ジャンプ",                    "Jump" },
            { "構え",                        "Stance" },
            { "ロック",                      "Lock" },
            { "必殺技",                      "Ult" },
            { "メニュー",                    "Menu" },

            // Tutorial Steps
            { "チュートリアル",              "TUTORIAL" },
            { "クリア!",                     "CLEAR!" },
            { "敵をロックオン",              "Lock On Target" },
            { "敵に注目する",                "Lock onto enemy" },
            { "4段コンボ",                   "4-Hit Combo" },
            { "4回連続で攻撃",               "Attack 4 times" },
            { "構えを切り替え",              "Switch Stance" },
            { "重撃 / 連撃を両方試す",       "Try Heavy & Speed" },
            { "落下攻撃",                    "Plunge Attack" },
            { "ジャンプ → 空中で攻撃",       "Jump, then Attack" },
            { "ダッシュ斬り",                "Dash Slash" },
            { "回避 → すぐ攻撃",             "Evade, then Attack" },
            { "ジャスト回避",                "Perfect Evade" },
            { "攻撃の直前に回避",            "Evade right before hit" },
            { "今すぐ攻撃で反撃!",           "Attack now to Counter!" },
            { "必殺技でトドメ",              "Ultimate Finish" },
            { "必殺技を放つ",                "Unleash Ultimate" },

            // Pause Screen
            { "ポーズ",                      "PAUSED" },
            { "ゲームに戻る",                "RESUME" },
            { "設定",                        "SETTINGS" },
            { "リトライ",                    "RETRY" },
            { "タイトルへ",                  "TITLE" },
            { "ゲーム終了",                  "EXIT" },
            { "現在の記録",                  "STATUS" },
            { "操作ガイド",                  "CONTROLS" },
            { "経過時間",                    "TIME" },
            { "撃破数",                      "DEFEATED" },
            { "最大コンボ",                  "MAX COMBO" },
            { "構え",                        "STANCE" },
            { "重撃（高威力・防御↑）",       "HEAVY (Power / Guard+)" },
            { "連撃（高速・被ダメ↑）",       "SPEED (Fast / Risk+)" },
            { "W/S 選択   ENTER 決定   ESC 戻る", "W/S Select   ENTER Confirm   ESC Resume" },

            // Pause Controls Reference
            { "連撃 / 回避直後にダッシュ斬り", "Combo / Dash Slash after Evade" },
            { "構え切替（重撃 / 連撃）",       "Switch Stance (Heavy / Speed)" },
            { "回避 / 直前回避でスロー",       "Evade / Perfect Dodge" },
            { "ジャンプ / 空中で落下攻撃",     "Jump / Air Plunge Attack" },
            { "ロックオン / 対象切替",         "Lock-On / Switch Target" },
            { "必殺技（ゲージ満タン時）",      "Ultimate (When Full)" },

            // Settings Screen
            { "設定",                        "SETTINGS" },
            { "一般",                        "GENERAL" },
            { "サウンド",                    "AUDIO" },
            { "画面",                        "DISPLAY" },
            { "カメラ",                      "CAMERA" },
            { "操作",                        "CONTROLS" },
            { "データ",                      "DATA" },

            { "言語 / Language",             "Language" },
            { "日本語",                      "Japanese" },
            { "English",                     "English" },
            { "HUD サイズ",                  "HUD Size" },
            { "小",                          "Small" },
            { "標準",                        "Normal" },
            { "大",                          "Large" },
            { "戦闘中の操作ヒント",          "In-Battle Hints" },

            { "マスター音量",                "Master Volume" },
            { "BGM 音量",                    "Music Volume" },
            { "効果音 音量",                 "SFX Volume" },

            { "フルスクリーン",              "Fullscreen" },
            { "ブルーム発光",                "Bloom" },
            { "ブルーム強度",                "Bloom Intensity" },
            { "アンチエイリアス (FXAA)",     "Anti-Aliasing (FXAA)" },

            { "カメラ感度",                  "Sensitivity" },
            { "視野角 (FOV)",                "Field of View" },
            { "横回転を反転",                "Invert X" },
            { "縦回転を反転",                "Invert Y" },
            { "ダッシュ時の動的FOV",         "Dynamic Dash FOV" },

            { "撃破時に自動で次をロック",    "Auto-Switch Lock-On" },
            { "攻撃",                        "Attack" },
            { "回避",                        "Evade" },
            { "ジャンプ",                    "Jump" },
            { "必殺技",                      "Ultimate" },
            { "ロックオン",                  "Lock-On" },
            { "ダッシュ",                    "Sprint" },
            { "キーを押してください...",      "Press any key..." },
            { "操作を初期設定に戻す",        "Reset Controls" },
            { "操作を初期化しました",        "Controls Reset!" },

            { "進行・記録データを初期化",    "Reset Progress & Records" },
            { "本当に初期化しますか？ (再クリック)", "Confirm Reset? (Click Again)" },
            { "進行データを初期化しました",  "Progress Reset!" },
            { "※音量・画面・操作設定は保持されます", "*Audio, Display & Controls are kept" },

            { "ON",                          "ON" },
            { "OFF",                         "OFF" },
            { "保存して閉じる",              "SAVE & CLOSE" },
            { "Q/E タブ   W/S 選択   A/D 変更   ESC 閉じる", "Q/E Tab   W/S Move   A/D Adjust   ESC Close" },

            // Result / Game Over Screen
            { "クリア!",                     "CLEAR!" },
            { "チュートリアル完了!",         "TUTORIAL CLEAR!" },
            { "EX クリア!",                  "EX CLEAR!" },
            { "ゲームオーバー",              "GAME OVER" },
            { "ランク",                      "RANK" },
            { "タイム",                      "TIME" },
            { "スコア",                      "SCORE" },
            { "被弾",                        "HITS" },
            { "ノーダメージ!",               "NO DAMAGE!" },
            { "新記録!",                     "NEW RECORD!" },
            { "本編解放!",                   "MAIN STAGE UNLOCKED!" },
            { "EXステージ解放!",             "EX STAGE UNLOCKED!" },
            { "本編へ進む",                  "PLAY STAGE" },
            { "EXに挑戦",                    "EX BOSS" },
            { "リトライ",                    "RETRY" },
            { "タイトル",                    "TITLE" },
            { "終了",                        "EXIT" }
        };
    } // namespace

    void SetLanguage(GameLanguage lang) noexcept
    {
        g_language = lang;
    }

    GameLanguage GetLanguage() noexcept
    {
        return g_language;
    }

    const char* Tr(TextId id) noexcept
    {
        const auto idx = static_cast<std::size_t>(id);
        if (idx >= static_cast<std::size_t>(TextId::Count))
        {
            return "";
        }
        return (g_language == GameLanguage::English) ? kTable[idx].en : kTable[idx].ja;
    }

    std::string FormatKeyName(const std::string& rawKey)
    {
        if (rawKey.empty()) return "?";
        if (rawKey == "LShift" || rawKey == "RShift") return "SHIFT";
        if (rawKey == "LCtrl"  || rawKey == "RCtrl")  return "CTRL";
        if (rawKey == "Space")                        return "SPACE";
        if (rawKey == "LMB")                          return (g_language == GameLanguage::Japanese) ? "左クリック" : "LMB";
        if (rawKey == "RMB")                          return (g_language == GameLanguage::Japanese) ? "右クリック" : "RMB";
        if (rawKey == "MMB")                          return (g_language == GameLanguage::Japanese) ? "中クリック" : "MMB";
        return rawKey;
    }

    const char* LocalizeCallout(const std::string& rawText) noexcept
    {
        const bool jp = (g_language == GameLanguage::Japanese);
        if (rawText.find("FLASH") != std::string::npos)
            return jp ? "閃光カウンター!" : "FLASH COUNTER!";
        if (rawText.find("COUNTER") != std::string::npos)
            return jp ? "カウンター!" : "COUNTER!";
        if (rawText.find("JUST") != std::string::npos || rawText.find("DODGE") != std::string::npos)
            return jp ? "ジャスト回避!" : "PERFECT!";
        if (rawText.find("POISE") != std::string::npos || rawText.find("ARMOR") != std::string::npos)
            return jp ? "ブレイク!" : "BREAK!";
        if (rawText.find("SHIELD") != std::string::npos || rawText.find("CORE") != std::string::npos)
            return jp ? "シールド破壊!" : "SHIELD BREAK!";
        if (rawText.find("ENRAGED") != std::string::npos || rawText.find("TWIN") != std::string::npos)
            return jp ? "激昂!" : "ENRAGED!";
        if (rawText.find("SWITCH") != std::string::npos)
            return jp ? "スイッチ斬り!" : "SWITCH SLASH!";
        if (rawText.find("DUAL") != std::string::npos || rawText.find("SPEED") != std::string::npos || rawText.find("連撃") != std::string::npos)
            return jp ? "連撃モード" : "SPEED STANCE";
        if (rawText.find("HEAVY") != std::string::npos || rawText.find("重撃") != std::string::npos)
            return jp ? "重撃モード" : "HEAVY STANCE";
        return rawText.c_str();
    }

    void LocalizeMissionBanner(
        const char* rawTitle,
        const char* rawSubtitle,
        std::string& outTitle,
        std::string& outSubtitle)
    {
        const std::string t = rawTitle ? rawTitle : "";
        const std::string s = rawSubtitle ? rawSubtitle : "";
        const bool jp = (g_language == GameLanguage::Japanese);

        if (t.find("AREA 1") != std::string::npos)
        {
            outTitle = jp ? "エリア 1" : "AREA 1";
            outSubtitle = jp ? "敵をすべて倒せ" : "Defeat all enemies";
            return;
        }
        if (t.find("AREA 2") != std::string::npos)
        {
            outTitle = jp ? "エリア 2" : "AREA 2";
            outSubtitle = jp ? "重装甲クラブを倒せ" : "Defeat Armored Crab";
            return;
        }
        if (t.find("FINAL AREA") != std::string::npos || t.find("ALPHA") != std::string::npos)
        {
            outTitle = jp ? "ボス戦" : "BOSS BATTLE";
            outSubtitle = jp ? "アルファ & オメガ" : "Alpha & Omega";
            return;
        }
        if (t.find("EX") != std::string::npos || t.find("TITAN") != std::string::npos)
        {
            outTitle = jp ? "EX ボス" : "EX BOSS";
            outSubtitle = "ASTRAL TITAN";
            return;
        }
        if (t.find("CLEAR") != std::string::npos || t.find("解放") != std::string::npos || t.find("OPEN") != std::string::npos)
        {
            outTitle = jp ? "エリアクリア!" : "AREA CLEAR!";
            outSubtitle = jp ? "次のエリアへ進もう" : "Proceed to next area";
            return;
        }

        outTitle = t;
        outSubtitle = s;
    }
} // namespace Game::UI

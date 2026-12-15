#include "Application/Scripts/UI/HUDCombatModules.h"
#include "Application/Scripts/UI/HUDLocalization.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>

namespace Game::UI
{
    void DrawWorldMarkersHUD(const CombatDrawArgs& args)
    {
        if (!args.World || !args.Camera || !args.HUD || !args.DrawList) return;
        ImDrawList* dl = args.DrawList;
        const HUDScaleContext& sc = args.Scale;
        const PlayHUDContext& hud = *args.HUD;
        const float t = hud.TotalTimeSec;

        // -----------------------------------------------------------------
        // 1. Non-Boss Enemy Overhead HP Bars (Pure Bar Only — Zero Name/Distance Clutter!)
        // -----------------------------------------------------------------
        for (const auto& entity : args.World->GetEntities())
        {
            if (!entity.Active || !entity.Combat.Enabled || entity.Combat.Team != Engine::Scene::CombatTeam::Enemy ||
                entity.Combat.IsBoss || entity.Combat.IsDead)
            {
                continue;
            }
            const System::Math::Vector3 headPos{
                entity.Transform.Position.X,
                entity.Transform.Position.Y + entity.Combat.HurtBoxHeight + 0.36f,
                entity.Transform.Position.Z
            };
            ImVec2 sp{};
            if (!args.ProjectToScreen(headPos, sp)) continue;

            const bool isLocked = (hud.LockedTargetId == entity.Id);
            const float barW = isLocked ? sc.S(112.0f) : sc.S(78.0f);
            const float barH = isLocked ? sc.S(8.0f)   : sc.S(6.0f);
            const float ratio = (entity.Combat.MaxHP > 0.0f)
                ? std::clamp(entity.Combat.CurrentHP / entity.Combat.MaxHP, 0.0f, 1.0f)
                : 0.0f;

            auto& trail = GetHUDAnimState().entityHpTrails[EntityKey(entity.Id)];
            trail.Update(ratio, args.Dt, t, 0.20f, 1.8f);

            const ImVec2 b0(sp.x - barW * 0.5f, sp.y - barH * 0.5f);
            const ImVec2 b1(sp.x + barW * 0.5f, sp.y + barH * 0.5f);

            DrawCleanGauge(
                dl, b0, b1,
                ratio, trail.trailRatio,
                isLocked ? kBladeCrimson : RGB{ 0.70f, 0.14f, 0.22f },
                isLocked ? kHotScarlet   : kBladeCrimson,
                kAstralGold, 2.0f, 0);

            if (entity.Combat.MaxPoise > 0.0f)
            {
                const float pRatio = entity.Combat.IsPoiseBroken
                    ? std::clamp(entity.Combat.PoiseBreakTimer / std::max(0.1f, hud.PoiseBreakDurationSec), 0.0f, 1.0f)
                    : std::clamp(entity.Combat.CurrentPoise / entity.Combat.MaxPoise, 0.0f, 1.0f);
                const float py0 = b1.y + sc.S(3.0f);
                const float py1 = py0 + sc.S(4.0f);
                DrawCleanGauge(
                    dl, ImVec2(b0.x, py0), ImVec2(b1.x, py1),
                    pRatio, pRatio,
                    entity.Combat.IsPoiseBroken ? kBladeCrimson : kWarmAmber,
                    entity.Combat.IsPoiseBroken ? kWarmAmber : kAstralGold,
                    kAstralWhite, 1.5f, 0);
            }
        }

        // -----------------------------------------------------------------
        // 2. Optical Lock-On Reticle (Clean Sight, Unified Weak-Point Highlight, Zero Text!)
        // -----------------------------------------------------------------
        Engine::Scene::EntityId weakPointShownEntity{};
        if (hud.LockedTargetId.IsValid())
        {
            if (const auto* target = args.World->FindEntity(hud.LockedTargetId))
            {
                if (target->Active && !target->Combat.IsDead)
                {
                    const bool isWeak = target->Combat.WeakPointActive;
                    if (isWeak) weakPointShownEntity = target->Id;

                    const System::Math::Vector3 aimPos = isWeak
                        ? target->Combat.WeakPointPosition
                        : System::Math::Vector3{
                            target->Transform.Position.X,
                            target->Transform.Position.Y + target->Combat.HurtBoxHeight * 0.62f,
                            target->Transform.Position.Z
                        };
                    ImVec2 c{};
                    if (args.ProjectToScreen(aimPos, c))
                    {
                        const float pulse  = 1.0f + std::sin(t * 5.0f) * 0.05f;
                        const float outerR = sc.S(isWeak ? 28.0f : 23.0f) * pulse;
                        const float innerR = sc.S(12.0f) * pulse;
                        const RGB priCol   = isWeak ? kAstralCyan : kHotScarlet;

                        const float rot = t * 1.6f;
                        for (int q = 0; q < 4; ++q)
                        {
                            const float a0 = rot + static_cast<float>(q) * (kPi * 0.5f) + 0.25f;
                            const float a1 = a0 + 0.90f;
                            dl->PathClear();
                            dl->PathArcTo(c, outerR, a0, a1, 14);
                            dl->PathStroke(ColRGB(priCol, 0.94f), 0, sc.S(2.2f));
                        }
                        DrawDiamondStroke(dl, c, innerR, ColRGB(kAstralWhite, 0.85f), sc.S(1.4f));
                        dl->AddCircleFilled(c, sc.S(2.6f), ColRGB(kAstralWhite, 1.0f), 10);
                    }
                }
            }
        }

        // Boss Weak-Point Crystal Marker (Only if NOT already locked onto it — eliminates double markers!)
        for (const auto& boss : args.World->GetEntities())
        {
            if (!boss.Active || !boss.Combat.IsAlive() || !boss.Combat.IsBoss ||
                !boss.Combat.WeakPointActive || boss.Id == weakPointShownEntity)
            {
                continue;
            }
            ImVec2 wp{};
            if (args.ProjectToScreen(boss.Combat.WeakPointPosition, wp))
            {
                const float wpPulse = 0.65f + 0.35f * std::sin(t * 10.0f);
                const float r = sc.S(18.0f + 4.0f * wpPulse);
                DrawDiamondStroke(dl, wp, r, ColRGB(kAstralCyan, 0.96f), sc.S(2.2f));
                DrawDiamondStroke(dl, wp, r * 0.58f, ColRGB(kAstralWhite, 0.90f), sc.S(1.4f));
                DrawDiamondFilled(dl, wp, sc.S(4.0f), ColRGB(kAstralWhite, 1.0f));
            }
        }

        // -----------------------------------------------------------------
        // 3. Unblockable Attack Telegraph (Bold Red Converging "!" Symbol Only — Instant Reflex!)
        // -----------------------------------------------------------------
        for (const auto& enemy : args.World->GetEntities())
        {
            if (!enemy.Active || !enemy.Combat.IsAlive() ||
                enemy.Combat.Team != Engine::Scene::CombatTeam::Enemy ||
                !enemy.EnemyAI.Enabled || !enemy.EnemyAI.IsAttacking ||
                !enemy.EnemyAI.CurrentAttackUnblockable ||
                (enemy.EnemyAI.CurrentAttackPhase != 1 && enemy.EnemyAI.CurrentAttackPhase != 2))
            {
                continue;
            }
            const System::Math::Vector3 warnPos{
                enemy.Transform.Position.X,
                enemy.Transform.Position.Y + enemy.Combat.HurtBoxHeight + 0.58f,
                enemy.Transform.Position.Z
            };
            ImVec2 ws{};
            if (!args.ProjectToScreen(warnPos, ws)) continue;

            const float flash = 0.55f + 0.45f * std::sin(t * 22.0f);
            const float converge = 1.0f - std::fmod(t * 2.5f, 1.0f);
            const float ringR = sc.S(15.0f + converge * 18.0f);

            DrawDiamondStroke(dl, ws, ringR, ColRGB(kHotScarlet, 0.92f * (1.0f - converge * 0.35f)), sc.S(2.4f));
            DrawDiamondFilled(dl, ws, sc.S(12.0f), ColRGB(kBladeCrimson, 0.85f + 0.15f * flash));
            DrawDiamondStroke(dl, ws, sc.S(13.5f), ColRGB(kAstralWhite, 0.95f), sc.S(1.6f));

            const float exSz = sc.F(22.0f, 16.0f);
            ImFont* exFont = PickNumericFont(exSz);
            const ImVec2 dim = exFont->CalcTextSizeA(exSz, FLT_MAX, 0.0f, "!");
            DrawTextShadow(dl, exFont, exSz, ImVec2(ws.x - dim.x * 0.5f, ws.y - dim.y * 0.5f), ColRGB(kAstralWhite, 1.0f), "!", 0.85f, 1.2f);
        }

        // -----------------------------------------------------------------
        // 4. Off-Screen Enemy Direction Arrows
        // -----------------------------------------------------------------
        if (args.Player && !args.Player->Combat.IsDead)
        {
            const System::Math::Vector3 camPos   = args.Camera->Position;
            const System::Math::Vector3 camFwd   = args.Camera->GetForward();
            const System::Math::Vector3 camRight = args.Camera->GetRight();
            const float cx = sc.CenterX();
            const float cy = sc.CenterY();
            const float rx = std::max(80.0f, sc.Size.x * 0.5f - sc.SafePadX - sc.S(18.0f));
            const float ry = std::max(60.0f, sc.Size.y * 0.5f - sc.SafePadY - sc.S(18.0f));

            for (const auto& enemy : args.World->GetEntities())
            {
                if (!enemy.Active || !enemy.Combat.IsAlive() || enemy.Combat.Team != Engine::Scene::CombatTeam::Enemy)
                    continue;
                const System::Math::Vector3 ePos{
                    enemy.Transform.Position.X,
                    enemy.Transform.Position.Y + enemy.Combat.HurtBoxHeight * 0.6f,
                    enemy.Transform.Position.Z
                };
                ImVec2 testSp{};
                if (args.ProjectToScreen(ePos, testSp) &&
                    testSp.x >= sc.Origin.x + 24.0f && testSp.x <= sc.Origin.x + sc.Size.x - 24.0f &&
                    testSp.y >= sc.Origin.y + 24.0f && testSp.y <= sc.Origin.y + sc.Size.y - 24.0f)
                {
                    continue;
                }

                const float dx = ePos.X - camPos.X;
                const float dz = ePos.Z - camPos.Z;
                const float dist = std::hypot(dx, dz);
                if (dist > 45.0f || dist < 0.05f) continue;

                const float fwdDot   = (dx * camFwd.X + dz * camFwd.Z) / dist;
                const float rightDot = (dx * camRight.X + dz * camRight.Z) / dist;
                float sx = rightDot;
                float sy = -fwdDot;
                const float sLen = std::hypot(sx, sy);
                if (sLen < 1e-4f) { sx = 0.0f; sy = 1.0f; }
                else { sx /= sLen; sy /= sLen; }

                const ImVec2 tip(cx + sx * rx, cy + sy * ry);
                const float ang = std::atan2(sy, sx);
                const bool isAtk = enemy.EnemyAI.Enabled && enemy.EnemyAI.IsAttacking &&
                                   (enemy.EnemyAI.CurrentAttackPhase == 1 || enemy.EnemyAI.CurrentAttackPhase == 2);
                const bool isDanger = isAtk && enemy.EnemyAI.CurrentAttackUnblockable;
                const float pulse = 0.55f + 0.45f * std::sin(t * (isDanger ? 20.0f : 10.0f));

                const float sz = sc.S(isDanger ? (15.0f + 3.0f * pulse) : (isAtk ? 12.5f : 9.5f));
                const RGB col  = isDanger ? kHotScarlet : (isAtk ? kWarmAmber : kBladeCrimson);
                const float a  = isDanger ? 0.96f : (isAtk ? 0.88f : 0.55f);

                const float cA = std::cos(ang), sA = std::sin(ang);
                const float pX = -sA, pY = cA;
                const ImVec2 p0(tip.x, tip.y);
                const ImVec2 p1(tip.x - cA * sz + pX * (sz * 0.58f), tip.y - sA * sz + pY * (sz * 0.58f));
                const ImVec2 p2(tip.x - cA * (sz * 0.65f), tip.y - sA * (sz * 0.65f));
                const ImVec2 p3(tip.x - cA * sz - pX * (sz * 0.58f), tip.y - sA * sz - pY * (sz * 0.58f));

                dl->AddTriangleFilled(p0, p1, p2, ColRGB(col, a));
                dl->AddTriangleFilled(p0, p2, p3, ColRGB(col, a));
                dl->AddLine(p0, p1, ColRGB(kAstralWhite, a * 0.85f), 1.3f);
                dl->AddLine(p0, p3, ColRGB(kAstralWhite, a * 0.85f), 1.3f);
            }
        }

        // -----------------------------------------------------------------
        // 5. Directional Damage Hit-Arc
        // -----------------------------------------------------------------
        if (hud.DamageDirIndicators && !hud.DamageDirIndicators->empty() && args.Player)
        {
            const System::Math::Vector3 camFwd   = args.Camera->GetForward();
            const System::Math::Vector3 camRight = args.Camera->GetRight();
            const float cx = sc.CenterX();
            const float cy = sc.CenterY();
            const float arcR = std::clamp(std::min(sc.Size.x, sc.Size.y) * 0.20f, 88.0f, 190.0f);

            for (const auto& ind : *hud.DamageDirIndicators)
            {
                const float lifeFrac = std::clamp(1.0f - (ind.Age / std::max(0.05f, ind.Lifetime)), 0.0f, 1.0f);
                const float a = std::pow(lifeFrac, 1.35f);
                if (a <= 0.01f) continue;

                const float dx = ind.SourceWorldPos.X - args.Player->Transform.Position.X;
                const float dz = ind.SourceWorldPos.Z - args.Player->Transform.Position.Z;
                const float dist = std::hypot(dx, dz);
                if (dist < 0.02f) continue;

                const float fwdDot   = (dx * camFwd.X + dz * camFwd.Z) / dist;
                const float rightDot = (dx * camRight.X + dz * camRight.Z) / dist;
                const float ang = std::atan2(-fwdDot, rightDot);
                const float halfSpan = ind.IsHeavy ? 0.42f : 0.32f;
                const float thick = sc.S(ind.IsHeavy ? 6.0f : 4.0f);
                const RGB col = ind.IsHeavy ? kHotScarlet : kBladeCrimson;

                dl->PathClear();
                dl->PathArcTo(ImVec2(cx, cy), arcR, ang - halfSpan, ang + halfSpan, 18);
                dl->PathStroke(ColRGB(col, a * 0.92f), 0, thick);
            }
        }

        // -----------------------------------------------------------------
        // 6. Crisp Damage Numbers & Localized Callouts
        // -----------------------------------------------------------------
        if (hud.DamagePopups)
        {
            for (const auto& popup : *hud.DamagePopups)
            {
                ImVec2 sp{};
                if (!args.ProjectToScreen(popup.WorldPosition, sp)) continue;

                const float life = std::max(popup.Lifetime, 0.01f);
                const float normAge = std::clamp(popup.Age / life, 0.0f, 1.0f);
                const float alpha = (normAge < 0.72f) ? 1.0f : std::clamp((1.0f - normAge) / 0.28f, 0.0f, 1.0f);
                const float popT = std::clamp(popup.Age / 0.13f, 0.0f, 1.0f);
                const float popScale = 1.38f + (1.0f - 1.38f) * EaseOutCubic(popT);

                const bool isCallout = !popup.CustomText.empty();
                char buf[64]{};
                if (isCallout) std::snprintf(buf, sizeof(buf), "%s", LocalizeCallout(popup.CustomText));
                else           std::snprintf(buf, sizeof(buf), "%d", popup.DamageAmount);

                const float basePx = isCallout ? sc.F(23.0f, 16.0f)
                                               : (popup.IsCritical ? sc.F(34.0f, 22.0f) : sc.F(24.0f, 16.0f));
                const float fontSize = basePx * popScale;
                ImFont* font = isCallout ? PickUIFont(fontSize) : PickNumericFont(fontSize);
                const ImVec2 tsz = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, buf);
                const ImVec2 pos(sp.x - tsz.x * 0.5f, sp.y - tsz.y * 0.5f);

                if (isCallout)
                {
                    RGB halo = kAstralCyan;
                    RGB col  = kAstralWhite;
                    if (popup.CustomText.find("COUNTER") != std::string::npos || popup.CustomText.find("SWITCH") != std::string::npos)
                    {
                        halo = kAstralGold; col = kAstralWhite;
                    }
                    else if (popup.CustomText.find("POISE") != std::string::npos || popup.CustomText.find("ARMOR") != std::string::npos)
                    {
                        halo = kWarmAmber; col = kAstralGold;
                    }
                    else if (popup.CustomText.find("ENRAGED") != std::string::npos)
                    {
                        halo = kHotScarlet; col = kAstralWhite;
                    }
                    DrawTextWithHalo(dl, font, fontSize, pos, ColRGB(col, alpha), halo, 0.48f, buf);
                }
                else if (popup.IsPlayerDamaged)
                {
                    DrawTextWithHalo(dl, font, fontSize, pos, ColRGB(kHotScarlet, alpha), kBladeCrimson, 0.45f, buf);
                }
                else if (popup.IsCritical)
                {
                    DrawTextWithHalo(dl, font, fontSize, pos, ColRGB(kAstralGold, alpha), kWarmAmber, 0.42f, buf);
                }
                else if (popup.IsArmoredResisted)
                {
                    DrawTextShadow(dl, font, fontSize * 0.85f, pos, ColRGB(kMutedSlate, alpha * 0.90f), buf, 0.78f, 1.2f);
                }
                else
                {
                    DrawTextShadow(dl, font, fontSize, pos, ColRGB(kAstralWhite, alpha), buf, 0.85f, 1.5f);
                }
            }
        }

        // -----------------------------------------------------------------
        // 7. 3D Next-Area Waypoint Beacon (Clean Diamond + Short Distance)
        // -----------------------------------------------------------------
        if (hud.HasNextAreaWaypoint && args.Player && !hud.IsPauseMenuOpen && !hud.IsSettingsMenuOpen)
        {
            const System::Math::Vector3 wp = hud.NextAreaWaypointPos;
            const float dx = wp.X - args.Player->Transform.Position.X;
            const float dy = wp.Y - args.Player->Transform.Position.Y;
            const float dz = wp.Z - args.Player->Transform.Position.Z;
            const float distM = std::sqrt(dx * dx + dy * dy + dz * dz);

            const DirectX::XMVECTOR pVec = DirectX::XMVectorSet(wp.X, wp.Y, wp.Z, 1.0f);
            const DirectX::XMVECTOR clipV = DirectX::XMVector4Transform(pVec, args.ViewProj);
            DirectX::XMFLOAT4 clip{};
            DirectX::XMStoreFloat4(&clip, clipV);

            const float padX = sc.SafePadX + sc.S(36.0f);
            const float padY = sc.SafePadY + sc.S(36.0f);
            const float cx = sc.CenterX();
            const float cy = sc.CenterY();
            float sx = cx, sy = cy;
            bool clamped = false;

            if (clip.w > 0.05f)
            {
                const float invW = 1.0f / clip.w;
                sx = sc.Origin.x + (clip.x * invW * 0.5f + 0.5f) * sc.Size.x;
                sy = sc.Origin.y + (0.5f - clip.y * invW * 0.5f) * sc.Size.y;
            }
            else
            {
                const float invW = 1.0f / std::max(0.05f, std::abs(clip.w));
                const float vx = -(clip.x * invW);
                const float vy =  (clip.y * invW);
                const float len = std::max(0.001f, std::hypot(vx, vy));
                sx = cx + (vx / len) * (sc.Size.x * 0.6f);
                sy = cy + (vy / len) * (sc.Size.y * 0.6f);
                clamped = true;
            }

            const float minX = sc.Origin.x + padX, maxX = sc.Origin.x + sc.Size.x - padX;
            const float minY = sc.Origin.y + padY, maxY = sc.Origin.y + sc.Size.y - padY;
            if (sx < minX || sx > maxX || sy < minY || sy > maxY)
            {
                const float dirX = sx - cx, dirY = sy - cy;
                const float sX = (std::abs(dirX) > 1e-4f) ? ((maxX - minX) * 0.5f / std::abs(dirX)) : 1e6f;
                const float sY = (std::abs(dirY) > 1e-4f) ? ((maxY - minY) * 0.5f / std::abs(dirY)) : 1e6f;
                const float k = std::min(sX, sY);
                sx = cx + dirX * k;
                sy = cy + dirY * k;
                clamped = true;
            }

            const float pulse = 0.5f + 0.5f * std::sin(t * 4.8f);
            const float bobY = clamped ? 0.0f : (std::sin(t * 3.2f) * sc.S(4.5f));
            const ImVec2 mp(sx, sy + bobY);
            const float r = sc.S(14.0f + 2.5f * pulse);

            DrawDiamondStroke(dl, mp, r, ColRGB(kAstralCyan, 0.94f), sc.S(2.0f));
            DrawDiamondFilled(dl, mp, sc.S(4.5f), ColRGB(kAstralGold, 0.98f));

            char lbl[48]{};
            std::snprintf(lbl, sizeof(lbl), "%s %dm", Tr(TextId::NextArea), static_cast<int>(std::round(distM)));
            const float lSz = sc.F(14.0f, 13.0f);
            ImFont* lf = PickUIFont(lSz);
            const ImVec2 ldim = lf->CalcTextSizeA(lSz, FLT_MAX, 0.0f, lbl);
            DrawStatusBadge(dl, ImVec2(mp.x - (ldim.x + 16.0f) * 0.5f, mp.y + r + sc.S(6.0f)), lbl, lSz, kAstralCyan, 0.95f);
        }
    }
} // namespace Game::UI

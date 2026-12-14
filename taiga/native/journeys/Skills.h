// Bear skills of the original docs/journeys.js: practice points per skill, five levels at fixed thresholds.
// Levels are published on the bus (taiga_skill_*); the modules of stages 2 and 3 apply their effects.
#pragma once
#include "../shared/TaigaMath.h"
#include <array>
#include <string>

namespace taiga::skills {

using aiverse::Real;
using aiverse::operator""_fx;

enum Skill : int { kStamina = 0, kSwimming = 1, kStrength = 2, kScent = 3, kHunting = 4, kSkills = 5 };
struct SkillDef { const char* id; const char* name; const char* hint; const char* bus; };
inline const std::array<SkillDef, kSkills>& defs() {
    static const std::array<SkillDef, kSkills> d{{
        {"stamina", "Выносливость", "Бегайте по суше", "taiga_skill_stamina"},
        {"swimming", "Плавание", "Плывите по глубокой воде", "taiga_skill_swimming"},
        {"strength", "Сила", "Копайте, стройте и отбивайте волков", "taiga_skill_strength"},
        {"scent", "Обоняние", "Идите по запаху добычи или ставьте метки", "taiga_skill_scent"},
        {"hunting", "Охота", "Ловите рыбу и догоняйте дичь", "taiga_skill_hunting"},
    }};
    return d;
}
// Effect line of the skill book (journeys.js skills[key][2]).
inline std::string effect(int skill, int n) {
    switch (skill) {
    case kStamina: return "Расход сил при беге −" + std::to_string(n * 8) + "%";
    case kSwimming: return "Скорость в воде +" + std::to_string(n * 8) + "%";
    case kStrength: return "Стройка +" + std::to_string(n * 10) + "% · защита +" + std::to_string(n * 2 / 10) + "," + std::to_string(n * 2 % 10) + " с";
    case kScent: return "Чуете добычу за " + std::to_string(15 + n * 4) + " м";
    default: return "Ширина захвата +" + std::to_string(n * 6) + "%";
    }
}
inline constexpr std::array<int, 6> kThresholds{0, 25, 70, 145, 250, 400};
inline constexpr int kMaxLevel = 5;
inline int level(Real practice) {
    int n = -1;
    for (int t : kThresholds) if (practice >= m::num(t)) ++n;
    return n < 0 ? 0 : n;
}

struct Progress {
    std::array<Real, kSkills> practice{};
    int levelOf(int s) const { return level(practice[size_t(s)]); }
};
// journeys.js train(): add practice (capped at 400); returns the new level when it rose, else -1.
inline int train(Progress& p, int skill, Real value) {
    if (value <= Real{} || p.levelOf(skill) == kMaxLevel) return -1;
    const int before = p.levelOf(skill);
    p.practice[size_t(skill)] = m::min(m::num(400), p.practice[size_t(skill)] + value);
    const int after = p.levelOf(skill);
    return after > before ? after : -1;
}

}  // namespace taiga::skills

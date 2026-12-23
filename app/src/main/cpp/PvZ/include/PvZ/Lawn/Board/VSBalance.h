#ifndef PVZ_LAWN_BOARD_VS_BALANCE_H
#define PVZ_LAWN_BOARD_VS_BALANCE_H

// Central tuning values for non-legacy Versus matches.
struct VSBalanceConfig {
    static constexpr int MAX_VS_RESOURCE = 2250;
    static constexpr int REPEAT_COST = 25;
    static constexpr int REPEAT_COST_DURATION_TICKS = 900;
    static constexpr int ECONOMY_RAMP_START_TICKS = 24000;
    static constexpr int ECONOMY_RAMP_STEP_TICKS = 3000;
    static constexpr int ECONOMY_RAMP_STEP_PERCENT = 10;
    static constexpr int ECONOMY_RAMP_FLOOR_PERCENT = 30;
    static constexpr int GRAVE_LIMIT_PER_ROW = 2;
    static constexpr int HEAVY_ZOMBIE_COOLDOWN_TICKS = 700;
    static constexpr int SYNCHRONIZED_ATTACK_WINDOW_TICKS = 200;
    static constexpr float SYNCHRONIZED_ATTACK_SPEED_MULTIPLIER = 1.12f;
    static constexpr int FRESH_GRAVE_PROTECTION_TICKS = 300;
    static constexpr int FRESH_GRAVE_DAMAGE_DIVISOR = 2;
    static constexpr int TARGET_BREAK_BRAIN_REWARD = 50;
    static constexpr int DUPLICATE_SHOOTER_SURCHARGE = 25;
    static constexpr int DEFENDER_REFRESH_NUMERATOR = 5;
    static constexpr int DEFENDER_REFRESH_DENOMINATOR = 4;
    static constexpr int GRAVE_PROJECTILE_DAMAGE_NUMERATOR = 3;
    static constexpr int GRAVE_PROJECTILE_DAMAGE_DENOMINATOR = 4;
    static constexpr int UNPROTECTED_RESOURCE_BITE_NUMERATOR = 135;
    static constexpr int UNPROTECTED_RESOURCE_BITE_DENOMINATOR = 100;
};

#endif // PVZ_LAWN_BOARD_VS_BALANCE_H
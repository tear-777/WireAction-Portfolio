#pragma once
#include <algorithm>

// 独立した1本分の長さと巻き取り。接続先やプレイヤー速度には依存しない。
struct WireReelState
{
    float length = 0.0f;
    float minimumLength = 1.0f;
    float reelSpeed = 8.0f;
    float extendSpeed = 8.0f;
    float automaticSpeed = 10.0f;
    float automaticDuration = 0.3f;
    float automaticDelay = 0.15f;
    float delayRemaining = 0.0f;
    float timeRemaining = 0.0f;
    void Begin(float distance)
    {
        length = distance;
        delayRemaining = automaticDelay;
        timeRemaining = automaticDuration;
    }
    void Clear()
    {
        length = 0.0f;
        delayRemaining = timeRemaining = 0.0f;
    }
    void Update(float fixedDeltaSeconds, bool reeling, bool extending, float maximumDistance)
    {
        if (fixedDeltaSeconds <= 0.0f) return;
        // -----------------------------------------
        // ワイヤー長の変更
        // -----------------------------------------

        // Eによる繰り出しを最優先する
        if (extending &&
            !reeling)
        {
            // 手動で伸ばした場合は接続直後の自動巻き取りを中止する
            delayRemaining =
                0.0f;

            timeRemaining =
                0.0f;

            length +=
                extendSpeed *
                fixedDeltaSeconds;
        }
        else
        {
            // -----------------------------------------
            // 自動巻き取り開始までの待機
            // -----------------------------------------

            float automaticReelDeltaSeconds =
                fixedDeltaSeconds;

            if (delayRemaining >
                0.0f)
            {
                const float delayTime =
                    (std::min)(
                        automaticReelDeltaSeconds,
                        delayRemaining);

                delayRemaining -=
                    delayTime;

                automaticReelDeltaSeconds -=
                    delayTime;
            }

            // -----------------------------------------
            // 待機終了後の自動巻き取り
            // -----------------------------------------

            if (automaticReelDeltaSeconds > 0.0f &&
                timeRemaining > 0.0f)
            {
                const float automaticReelTime =
                    (std::min)(
                        automaticReelDeltaSeconds,
                        timeRemaining);

                length -=
                    automaticSpeed *
                    automaticReelTime;

                timeRemaining -=
                    automaticReelTime;
            }

            // Qによる手動巻き取り
            if (reeling &&
                !extending)
            {
                length -=
                    reelSpeed *
                    fixedDeltaSeconds;
            }
        }

        // ワイヤー長を有効範囲に収める
        length =
            std::clamp(
                length,
                (std::min)(minimumLength, maximumDistance),
                maximumDistance);
    }
};

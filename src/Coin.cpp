#include "Coin.h"

#include "Bookkeeper.h"
#include "GameState.h"
#include "LightsManager.h"
#include "MessageManager.h"
#include "PrefsManager.h"
#include "RageLog.h"
#include "ScreenManager.h"
#include "global.h"

void Coin::InsertCoin(int num, bool count_in_bookkeeping) {
  if (count_in_bookkeeping) {
    LIGHTSMAN->PulseCoinCounter();
    BOOKKEEPER->CoinInserted();
  }
  int num_coins_old = GAMESTATE->coins_;

  // Don't allow GAMESTATE's coin count to become negative.
  if (GAMESTATE->coins_ + num >= 0) {
    GAMESTATE->coins_.Set(GAMESTATE->coins_ + num);
  }

  int credits = GAMESTATE->coins_ / PREFSMAN->coins_per_credit_;
  bool max_credits = credits >= PREFSMAN->max_num_credits_;
  if (max_credits) {
    GAMESTATE->coins_.Set(
        PREFSMAN->max_num_credits_ * PREFSMAN->coins_per_credit_);
  }

  LOG->Trace(
      "%i coins inserted, %i needed to play", GAMESTATE->coins_.Get(),
      PREFSMAN->coins_per_credit_.Get());

  // On InsertCoin, make sure to update Coins file
  BOOKKEEPER->WriteCoinsFile(GAMESTATE->coins_.Get());

  // If inserting coins, play an appropriate sound; if deducting coins, don't
  // play anything.
  if (num > 0) {
    if (num_coins_old != GAMESTATE->coins_) {
      SCREENMAN->PlayCoinSound();
    } else {
      SCREENMAN->PlayInvalidSound();
    }
  }

  /* If AutoJoin and a player is already joined, then try to join a player.
   * (If no players are joined, they'll join on the first JoinInput.) */
  if (GAMESTATE->auto_join_.Get() && GAMESTATE->GetNumSidesJoined() > 0) {
    if (GAMESTATE->GetNumSidesJoined() > 0 && GAMESTATE->JoinPlayers()) {
      SCREENMAN->PlayStartSound();
    }
  }

  // TODO: remove this redundant message and things that depend on it
  Message msg("CoinInserted");
  // below params are unused
  // msg.SetParam( "Coins", GAMESTATE->m_iCoins );
  // msg.SetParam( "Inserted", iNum );
  // msg.SetParam( "MaxCredits", bMaxCredits );
  MESSAGEMAN->Broadcast(msg);
}

void Coin::InsertCredit() { InsertCoin(PREFSMAN->coins_per_credit_, false); }

void Coin::ClearCredits() {
  LOG->Trace("%i coins cleared", GAMESTATE->coins_.Get());
  GAMESTATE->coins_.Set(0);
  SCREENMAN->PlayInvalidSound();

  // Update Coins file to make sure credits are cleared.
  BOOKKEEPER->WriteCoinsFile(GAMESTATE->coins_.Get());

  // TODO: remove this redundant message and things that depend on it
  Message msg("CoinInserted");
  // below params are unused
  // msg.SetParam( "Coins", GAMESTATE->m_iCoins );
  // msg.SetParam( "Clear", true );
  MESSAGEMAN->Broadcast(msg);
}

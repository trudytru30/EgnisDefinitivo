#include "Dialogue/EgnisEventActions.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "Cards/BaseCard.h"
#include "Characters/HeroRuntimeData.h"
#include "CoreAndSystems/EgnisGameplayTags.h"
#include "CoreAndSystems/RunProgressionSubsystem.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Map/EventCombatSubsystem.h"
#include "HAL/IConsoleManager.h"
#include "Progression/RunModifierSubsystem.h"
#include "Progression/RunState.h"
#include "CoreAndSystems/CombatEnvironmentSubsystem.h"
#include "Dialogue/EgnisEventFlagSubsystem.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Characters/HeroDataAsset.h"
#include "Progression/EgnisRewardSettings.h"

DEFINE_LOG_CATEGORY_STATIC(LogEgnisEventActions, Log, All);

namespace
{
	// Héroe al azar entre los desbloqueados de la run (None si no hay ninguno que cumpla el filtro)
	FName PickRandomHero(const URunProgressionSubsystem* Run, bool bOnlyWithWounds, bool bOnlyBelowMaxWounds)
	{
		TArray<FName> Candidates;
		for (const FHeroRuntimeData& Hero : Run->GetUnlockedHeroes())
		{
			if (bOnlyWithWounds && Hero.Wounds.Num() == 0) continue;
			if (bOnlyBelowMaxWounds && Hero.Wounds.Num() >= EgnisRun::MaxWoundsPerHero) continue;
			Candidates.Add(Hero.HeroId);
		}
		return Candidates.Num() > 0 ? Candidates[FMath::RandRange(0, Candidates.Num() - 1)] : NAME_None;
	}

	// Lee "Power=2", "DamageDealt=0.5"... y lo mete en el modificador. Devuelve false si no reconoce la clave.
	bool ParseModifierValue(const FString& Key, float Value, FRunModifier& Mod)
	{
		if (Key.Equals(TEXT("Power"), ESearchCase::IgnoreCase))       { Mod.StatDeltas.Add(ERunModifierStat::Power, Value); return true; }
		if (Key.Equals(TEXT("Piety"), ESearchCase::IgnoreCase))       { Mod.StatDeltas.Add(ERunModifierStat::Piety, Value); return true; }
		if (Key.Equals(TEXT("Speed"), ESearchCase::IgnoreCase))       { Mod.StatDeltas.Add(ERunModifierStat::Speed, Value); return true; }
		if (Key.Equals(TEXT("Range"), ESearchCase::IgnoreCase))       { Mod.StatDeltas.Add(ERunModifierStat::Range, Value); return true; }
		if (Key.Equals(TEXT("DamageDealt"), ESearchCase::IgnoreCase)) { Mod.DamageDealtMultiplier = Value; return true; }
		if (Key.Equals(TEXT("DamageTaken"), ESearchCase::IgnoreCase)) { Mod.DamageTakenMultiplier = Value; return true; }
		return false;
	}
	
	// Último héroe elegido por un Buff de un solo héroe: lo usa "previousCharacter" ("mismo personaje que el efecto anterior")
	FName GLastBuffHero = NAME_None;

	// "DA_Tothüm" -> "tothum": sin prefijo DA_, sin tildes y en minúsculas, para comparar nombres escritos a mano
	FString NormalizeName(const FString& Name)
	{
		FString Out = Name.ToLower();
		Out.RemoveFromStart(TEXT("da_"));
		Out.ReplaceInline(TEXT("ü"), TEXT("u")); Out.ReplaceInline(TEXT("é"), TEXT("e")); Out.ReplaceInline(TEXT("á"), TEXT("a"));
		Out.ReplaceInline(TEXT("í"), TEXT("i")); Out.ReplaceInline(TEXT("ó"), TEXT("o")); Out.ReplaceInline(TEXT("ú"), TEXT("u"));
		Out.ReplaceInline(TEXT("ñ"), TEXT("n"));
		return Out;
	}

	// Busca el HeroId real del roster a partir de "Laksos", "DA_Laksos", "tothum"...
	FName ResolveHeroId(const URunProgressionSubsystem* Run, const FString& Name)
	{
		const FString Wanted = NormalizeName(Name);
		for (const FHeroRuntimeData& Hero : Run->GetAllHeroes())
		{
			if (NormalizeName(Hero.HeroId.ToString()) == Wanted)
			{
				return Hero.HeroId;
			}
		}
		return NAME_None;
	}

	bool IsAllOrNumber(const FString& Token)
	{
		return Token.Equals(TEXT("All"), ESearchCase::IgnoreCase) || (Token.Len() > 0 && Token.IsNumeric() && !Token.Contains(TEXT(".")));
	}

	// Claves del Buff: PowerStat=2 (multiplica), RandomStat=5 (suma a una stat al azar), DamageTaken=1.5 (multiplica)...
	bool ParseBuffValue(const FString& Key, float Value, FRunModifier& Mod)
	{
		if (Key.Equals(TEXT("PowerStat"), ESearchCase::IgnoreCase))  { Mod.StatMultipliers.Add(ERunModifierStat::Power, Value); return true; }
		if (Key.Equals(TEXT("PietyStat"), ESearchCase::IgnoreCase))  { Mod.StatMultipliers.Add(ERunModifierStat::Piety, Value); return true; }
		if (Key.Equals(TEXT("RangeStat"), ESearchCase::IgnoreCase))  { Mod.StatMultipliers.Add(ERunModifierStat::Range, Value); return true; }
		if (Key.Equals(TEXT("VelocityStat"), ESearchCase::IgnoreCase) || Key.Equals(TEXT("SpeedStat"), ESearchCase::IgnoreCase))
		{
			Mod.StatMultipliers.Add(ERunModifierStat::Speed, Value);
			return true;
		}
		// Movement=1 suma 1 al movimiento, Movement=-1 le resta 1 (a diferencia de VelocityStat, que multiplica)
		if (Key.Equals(TEXT("Movement"), ESearchCase::IgnoreCase)) { Mod.StatDeltas.Add(ERunModifierStat::Speed, Value); return true; }
		if (Key.Equals(TEXT("VitalityStat"), ESearchCase::IgnoreCase)) { Mod.VitalityMultiplier = Value; return true; }
		if (Key.Equals(TEXT("RandomStat"), ESearchCase::IgnoreCase))   { Mod.RandomStatDelta = Value; return true; }
		return ParseModifierValue(Key, Value, Mod); // DamageDealt, DamageTaken y las claves de suma de siempre
	}

	// Cartas de color (sin las versiones Grey, que son el ConvertedCard de otra carta)
	void GetAllRewardCards(TArray<UBaseCard*>& OutCards)
	{
		FAssetRegistryModule& Module = FModuleManager::LoadModuleChecked<FAssetRegistryModule>(TEXT("AssetRegistry"));
		TArray<FAssetData> Assets;
		Module.Get().GetAssetsByClass(UBaseCard::StaticClass()->GetClassPathName(), Assets, true);

		TArray<UBaseCard*> All;
		TSet<const UBaseCard*> Converted;
		for (const FAssetData& Data : Assets)
		{
			if (UBaseCard* Card = Cast<UBaseCard>(Data.GetAsset()))
			{
				All.Add(Card);
				if (const UBaseCard* Grey = Card->GetConvertedCard())
				{
					Converted.Add(Grey);
				}
			}
		}
		for (UBaseCard* Card : All)
		{
			if (!Converted.Contains(Card))
			{
				OutCards.Add(Card);
			}
		}
	}
	// Todos los héroes del proyecto (assets), estén o no en la run
	TArray<UHeroDataAsset*> FindAllHeroAssets()
	{
		TArray<FAssetData> List;
		IAssetRegistry::GetChecked().GetAssetsByClass(UHeroDataAsset::StaticClass()->GetClassPathName(), List, true);

		TArray<UHeroDataAsset*> Out;
		for (const FAssetData& Data : List)
		{
			if (UHeroDataAsset* Asset = Cast<UHeroDataAsset>(Data.GetAsset()))
			{
				Out.Add(Asset);
			}
		}
		return Out;
	}
}

bool UEgnisEventActions::ExecuteAction(UObject* WorldContextObject, const FString& Action)
{
	UWorld* World = GEngine ? GEngine->GetWorldFromContextObject(WorldContextObject, EGetWorldErrorMode::LogAndReturnNull) : nullptr;
	UGameInstance* GI = World ? World->GetGameInstance() : nullptr;
	URunProgressionSubsystem* Run = GI ? GI->GetSubsystem<URunProgressionSubsystem>() : nullptr;
	if (!Run)
	{
		UE_LOG(LogEgnisEventActions, Error, TEXT("Accion '%s': no hay subsistema de run."), *Action);
		return false;
	}

	TArray<FString> Tokens;
	Action.TrimStartAndEnd().ParseIntoArray(Tokens, TEXT(" "), true);
	if (Tokens.Num() == 0)
	{
		return false;
	}

	const FString& Command = Tokens[0];
	const FString Arg = Tokens.Num() > 1 ? Tokens[1] : FString();
	const int32 Amount = Arg.IsEmpty() ? 1 : FCString::Atoi(*Arg);

	if (Command.Equals(TEXT("AddBones"), ESearchCase::IgnoreCase))
	{
		Run->AddBones(Amount);
	}
	else if (Command.Equals(TEXT("AddRandomWound"), ESearchCase::IgnoreCase))
	{
		const FName Hero = PickRandomHero(Run, false, true);
		if (!Hero.IsNone())
		{
			Run->AddRandomWound(Hero);
		}
	}
	else if (Command.Equals(TEXT("HealWound"), ESearchCase::IgnoreCase))
	{
		const FName Hero = PickRandomHero(Run, true, false);
		if (!Hero.IsNone())
		{
			Run->HealOneWound(Hero);
		}
	}
	else if (Command.Equals(TEXT("RestoreCampfire"), ESearchCase::IgnoreCase))
	{
		Run->RestoreCampfire(Amount);
	}
	else if (Command.Equals(TEXT("LoseCampfire"), ESearchCase::IgnoreCase))
	{
		Run->LoseCampfire();
	}
	else if (Command.Equals(TEXT("AddRelic"), ESearchCase::IgnoreCase) && !Arg.IsEmpty())
	{
		Run->AddRelic(FName(*Arg));
	}
	else if (Command.Equals(TEXT("RemoveRandomCard"), ESearchCase::IgnoreCase))
	{
		const int32 NumCards = Run->GetDeckCards().Num();
		if (NumCards > 0)
		{
			Run->RemoveCardFromDeck(FMath::RandRange(0, NumCards - 1));
		}
	}
	else if (Command.Equals(TEXT("AddRandomCard"), ESearchCase::IgnoreCase))
	{
		// Provisional (diseño): sale de todas las cartas del juego. Luego se podrá filtrar por culto o rareza.
		TArray<UBaseCard*> Pool;
		GetAllRewardCards(Pool);
		if (Pool.Num() == 0)
		{
			UE_LOG(LogEgnisEventActions, Warning, TEXT("AddRandomCard: no se ha encontrado ninguna carta."));
			return false;
		}
		for (int32 Index = 0; Index < FMath::Max(1, Amount); ++Index)
		{
			Run->AddCardToDeck(Pool[FMath::RandRange(0, Pool.Num() - 1)]);
		}
	}
	else if (Command.Equals(TEXT("UnlockHero"), ESearchCase::IgnoreCase) && !Arg.IsEmpty())
	{
		Run->UnlockHero(FName(*Arg));
	}
		else if (Command.Equals(TEXT("AddFlame"), ESearchCase::IgnoreCase))
	{
		// Igual que RestoreCampfire: sin pasar del maximo. Sin numero = 1
		Run->RestoreCampfire(Amount);
	}
	else if (Command.Equals(TEXT("RemoveFlame"), ESearchCase::IgnoreCase))
	{
		// N veces LoseCampfire. Si la fogata llega a 0 la run termina y se corta el bucle
		for (int32 Index = 0; Index < FMath::Max(1, Amount); ++Index)
		{
			if (Run->LoseCampfire())
			{
				break;
			}
		}
	}
	else if (Command.Equals(TEXT("RemoveBones"), ESearchCase::IgnoreCase))
	{
		// Quita como mucho los que haya: un evento no debe fallar por falta de huesos
		const int32 ToRemove = FMath::Min(FMath::Max(1, Amount), Run->GetBones());
		if (ToRemove > 0)
		{
			Run->SpendBones(ToRemove);
		}
	}
	else if (Command.Equals(TEXT("RemoveCard"), ESearchCase::IgnoreCase))
	{
		// RemoveCard [choiceCharacter|randomCharacter] [N]
		// El mazo es de toda la caravana, no de un heroe: el objetivo no filtra nada.
		// choiceCharacter: sin pantalla de eleccion, se quita al azar.
		int32 Count = 1;
		for (int32 Index = 1; Index < Tokens.Num(); ++Index)
		{
			if (Tokens[Index].IsNumeric())
			{
				Count = FMath::Max(1, FCString::Atoi(*Tokens[Index]));
			}
			else if (Tokens[Index].Equals(TEXT("choiceCharacter"), ESearchCase::IgnoreCase))
			{
				UE_LOG(LogEgnisEventActions, Warning, TEXT("RemoveCard choiceCharacter: sin UI de eleccion, se quita al azar."));
			}
		}
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const int32 NumCards = Run->GetDeckCards().Num();
			if (NumCards == 0)
			{
				break;
			}
			Run->RemoveCardFromDeck(FMath::RandRange(0, NumCards - 1));
		}
	}
	else if (Command.Equals(TEXT("AddCharacter"), ESearchCase::IgnoreCase) && !Arg.IsEmpty())
	{
		// AddCharacter <HeroId|Nombre>            -> ese heroe (vale "Laksos" o "DA_Laksos")
		// AddCharacter randomCharacter [N]        -> N heroes que aun no estan en el equipo y que cumplen unlockedX
		TArray<UHeroDataAsset*> ToAdd;
		if (Arg.Equals(TEXT("randomCharacter"), ESearchCase::IgnoreCase))
		{
			UEgnisEventFlagSubsystem* Flags = GI->GetSubsystem<UEgnisEventFlagSubsystem>();
			TArray<UHeroDataAsset*> Candidates;
			for (UHeroDataAsset* Asset : FindAllHeroAssets())
			{
				const FName HeroId = URunProgressionSubsystem::GetHeroId(Asset);
				FHeroRuntimeData InRun;
				if (Run->GetHeroState(HeroId, InRun) && InRun.bIsUnlocked)
				{
					continue; // ya esta en el equipo
				}
				const FName UnlockedFlag(*(FString(TEXT("unlocked")) + NormalizeName(HeroId.ToString())));
				if (!Flags || Flags->GetFlag(UnlockedFlag))
				{
					Candidates.Add(Asset);
				}
			}
			const int32 Wanted = Tokens.Num() > 2 ? FMath::Max(1, FCString::Atoi(*Tokens[2])) : 1;
			for (int32 Pick = 0; Pick < Wanted && Candidates.Num() > 0; ++Pick)
			{
				const int32 At = FMath::RandRange(0, Candidates.Num() - 1);
				ToAdd.Add(Candidates[At]);
				Candidates.RemoveAtSwap(At);
			}
			if (ToAdd.Num() == 0)
			{
				UE_LOG(LogEgnisEventActions, Warning, TEXT("AddCharacter randomCharacter: no queda ningun heroe fuera del equipo que cumpla unlockedX."));
				return false;
			}
		}
		else
		{
			UHeroDataAsset* Found = nullptr;
			for (UHeroDataAsset* Asset : FindAllHeroAssets())
			{
				if (NormalizeName(Asset->GetName()) == NormalizeName(Arg))
				{
					Found = Asset;
					break;
				}
			}
			if (!Found)
			{
				UE_LOG(LogEgnisEventActions, Warning, TEXT("AddCharacter: heroe desconocido '%s'."), *Arg);
				return false;
			}
			ToAdd.Add(Found);
		}
		for (UHeroDataAsset* Asset : ToAdd)
		{
			Run->AddHeroToRun(Asset, true);
		}
	}
	else if (Command.Equals(TEXT("Modifier"), ESearchCase::IgnoreCase) && Tokens.Num() >= 3)
	{
		// Modifier <Objetivo> <Clave=Valor> [<Clave=Valor>...] x<Combates>
		// Objetivo: all | Egnis | Doru | Mern | Wers | random | <HeroId>
		// Claves: Power, Piety, Speed, Range (suman), DamageDealt, DamageTaken (multiplican: 0.5 = mitad, 2 = doble)
		URunModifierSubsystem* Mods = GI->GetSubsystem<URunModifierSubsystem>();
		if (!Mods)
		{
			return false;
		}

		FRunModifier Mod;
		const FString& Target = Tokens[1];
		if (Target.Equals(TEXT("Egnis"), ESearchCase::IgnoreCase))      { Mod.Cult = TAG_Cult_Egnis; }
		else if (Target.Equals(TEXT("Doru"), ESearchCase::IgnoreCase))  { Mod.Cult = TAG_Cult_Doru; }
		else if (Target.Equals(TEXT("Mern"), ESearchCase::IgnoreCase) || Target.Equals(TEXT("Mérn"), ESearchCase::IgnoreCase)) { Mod.Cult = TAG_Cult_Mern; }
		else if (Target.Equals(TEXT("Wers"), ESearchCase::IgnoreCase))  { Mod.Cult = TAG_Cult_Wers; }
		else if (Target.Equals(TEXT("random"), ESearchCase::IgnoreCase))
		{
			Mod.HeroId = PickRandomHero(Run, false, false);
			if (Mod.HeroId.IsNone())
			{
				return false;
			}
		}
		else if (!Target.Equals(TEXT("all"), ESearchCase::IgnoreCase))
		{
			Mod.HeroId = FName(*Target);
		}

		bool bAnyEffect = false;
		for (int32 Index = 2; Index < Tokens.Num(); ++Index)
		{
			FString Key, Value;
			if (Tokens[Index].Split(TEXT("="), &Key, &Value))
			{
				bAnyEffect |= ParseModifierValue(Key, FCString::Atof(*Value), Mod);
			}
			else if (Tokens[Index].StartsWith(TEXT("x"), ESearchCase::IgnoreCase))
			{
				Mod.CombatsLeft = FMath::Max(1, FCString::Atoi(*Tokens[Index].Mid(1)));
			}
		}

		if (!bAnyEffect)
		{
			UE_LOG(LogEgnisEventActions, Warning, TEXT("Modifier sin ningun efecto valido: '%s'"), *Action);
			return false;
		}
		Mods->AddModifier(Mod);
	}
	else if ((Command.Equals(TEXT("Buff"), ESearchCase::IgnoreCase) || Command.Equals(TEXT("Debuff"), ESearchCase::IgnoreCase)) && Tokens.Num() >= 3)
	{
		// Buff <Objetivo> [N|All] <Clave=Valor>... x<Combates>
		// Objetivo: all | randomCharacter | randomEgnis/Doru/Mern/Wers | previousCharacter | choiceCharacter | <HeroId>
		URunModifierSubsystem* Mods = GI->GetSubsystem<URunModifierSubsystem>();
		if (!Mods)
		{
			return false;
		}

		FRunModifier Template;
		bool bAnyEffect = false;
		int32 Index = 2;
		FString CountToken;
		if (Index < Tokens.Num() && IsAllOrNumber(Tokens[Index]))
		{
			CountToken = Tokens[Index++];
		}
		for (; Index < Tokens.Num(); ++Index)
		{
			FString Key, Value;
			if (Tokens[Index].Split(TEXT("="), &Key, &Value))
			{
				bAnyEffect |= ParseBuffValue(Key, FCString::Atof(*Value), Template);
			}
			else if (Tokens[Index].StartsWith(TEXT("x"), ESearchCase::IgnoreCase))
			{
				Template.CombatsLeft = FMath::Max(1, FCString::Atoi(*Tokens[Index].Mid(1)));
			}
		}
		if (!bAnyEffect)
		{
			UE_LOG(LogEgnisEventActions, Warning, TEXT("Buff sin ningun efecto valido: '%s'"), *Action);
			return false;
		}

		const FString& Target = Tokens[1];
		const bool bAll = CountToken.Equals(TEXT("All"), ESearchCase::IgnoreCase);
		const int32 Count = bAll || CountToken.IsEmpty() ? 1 : FMath::Max(1, FCString::Atoi(*CountToken));

		// Héroes que reciben el buff (vacío = un solo modificador general: todos o un culto)
		TArray<FName> Heroes;
		if (Target.Equals(TEXT("all"), ESearchCase::IgnoreCase))
		{
			// sin filtro: todos los desplegados
		}
		else if (Target.Equals(TEXT("randomEgnis"), ESearchCase::IgnoreCase)) { Template.Cult = TAG_Cult_Egnis; }
		else if (Target.Equals(TEXT("randomDoru"), ESearchCase::IgnoreCase))  { Template.Cult = TAG_Cult_Doru; }
		else if (Target.Equals(TEXT("randomMern"), ESearchCase::IgnoreCase))  { Template.Cult = TAG_Cult_Mern; }
		else if (Target.Equals(TEXT("randomWers"), ESearchCase::IgnoreCase))  { Template.Cult = TAG_Cult_Wers; }
		else if (Target.Equals(TEXT("previousCharacter"), ESearchCase::IgnoreCase))
		{
			if (GLastBuffHero.IsNone())
			{
				UE_LOG(LogEgnisEventActions, Warning, TEXT("Buff previousCharacter: no hay un efecto anterior sobre un heroe."));
				return false;
			}
			Heroes.Add(GLastBuffHero);
		}
		else if (Target.Equals(TEXT("randomCharacter"), ESearchCase::IgnoreCase) || Target.Equals(TEXT("choiceCharacter"), ESearchCase::IgnoreCase))
		{
			if (Target.Equals(TEXT("choiceCharacter"), ESearchCase::IgnoreCase))
			{
				UE_LOG(LogEgnisEventActions, Warning, TEXT("Buff choiceCharacter: sin UI de eleccion, se elige al azar."));
			}
			TArray<FName> Candidates;
			for (const FHeroRuntimeData& Hero : Run->GetUnlockedHeroes()) { Candidates.Add(Hero.HeroId); }
			const int32 Wanted = bAll ? Candidates.Num() : Count;
			for (int32 Pick = 0; Pick < Wanted && Candidates.Num() > 0; ++Pick)
			{
				const int32 At = FMath::RandRange(0, Candidates.Num() - 1);
				Heroes.Add(Candidates[At]);
				Candidates.RemoveAtSwap(At);
			}
			if (Heroes.Num() == 0)
			{
				return false;
			}
		}
		else
		{
			const FName HeroId = ResolveHeroId(Run, Target);
			if (HeroId.IsNone())
			{
				UE_LOG(LogEgnisEventActions, Warning, TEXT("Buff: objetivo desconocido '%s'."), *Target);
				return false;
			}
			Heroes.Add(HeroId);
		}

		if (!CountToken.IsEmpty() && !bAll && Template.Cult.IsValid())
		{
			UE_LOG(LogEgnisEventActions, Warning, TEXT("Buff %s %s: el culto afecta a todos sus heroes, el numero se ignora."), *Target, *CountToken);
		}

		if (Heroes.Num() == 0)
		{
			Mods->AddModifier(Template);
		}
		else
		{
			for (const FName& HeroId : Heroes)
			{
				FRunModifier ForHero = Template;
				ForHero.HeroId = HeroId;
				Mods->AddModifier(ForHero);
			}
			GLastBuffHero = Heroes.Num() == 1 ? Heroes[0] : NAME_None;
		}
	}
		else if (Command.Equals(TEXT("Heal"), ESearchCase::IgnoreCase) && Tokens.Num() >= 3)
	{
		// Heal <Objetivo> [N|All] <Cantidad>
		// Cantidad: 20 (puntos de vida) | 25% (de la maxima) | full (completa)
		// Objetivo: all | randomCharacter | choiceCharacter | previousCharacter | <HeroId>
		const FString& AmountToken = Tokens.Last();
		float Flat = 0.f;
		float Percent = 0.f;
		bool bFull = false;
		if (AmountToken.Equals(TEXT("full"), ESearchCase::IgnoreCase))
		{
			bFull = true;
		}
		else if (AmountToken.EndsWith(TEXT("%")))
		{
			Percent = FCString::Atof(*AmountToken.LeftChop(1)) / 100.f;
		}
		else if (AmountToken.IsNumeric())
		{
			Flat = FCString::Atof(*AmountToken);
		}
		if (!bFull && Flat <= 0.f && Percent <= 0.f)
		{
			UE_LOG(LogEgnisEventActions, Warning, TEXT("Heal: cantidad no valida '%s' (usa 20, 25%% o full)."), *AmountToken);
			return false;
		}

		FString CountToken;
		if (Tokens.Num() >= 4 && IsAllOrNumber(Tokens[2]))
		{
			CountToken = Tokens[2];
		}
		const FString& Target = Tokens[1];
		const bool bAll = Target.Equals(TEXT("all"), ESearchCase::IgnoreCase) || CountToken.Equals(TEXT("All"), ESearchCase::IgnoreCase);
		const int32 Count = bAll || CountToken.IsEmpty() ? 1 : FMath::Max(1, FCString::Atoi(*CountToken));

		TArray<FName> Heroes;
		if (Target.Equals(TEXT("all"), ESearchCase::IgnoreCase))
		{
			for (const FHeroRuntimeData& Hero : Run->GetUnlockedHeroes()) { Heroes.Add(Hero.HeroId); }
		}
		else if (Target.Equals(TEXT("previousCharacter"), ESearchCase::IgnoreCase))
		{
			if (GLastBuffHero.IsNone())
			{
				UE_LOG(LogEgnisEventActions, Warning, TEXT("Heal previousCharacter: no hay un efecto anterior sobre un heroe."));
				return false;
			}
			Heroes.Add(GLastBuffHero);
		}
		else if (Target.Equals(TEXT("randomCharacter"), ESearchCase::IgnoreCase) || Target.Equals(TEXT("choiceCharacter"), ESearchCase::IgnoreCase))
		{
			if (Target.Equals(TEXT("choiceCharacter"), ESearchCase::IgnoreCase))
			{
				UE_LOG(LogEgnisEventActions, Warning, TEXT("Heal choiceCharacter: sin UI de eleccion, se elige al azar."));
			}
			TArray<FName> Candidates;
			const UEgnisRewardSettings* HealSettings = GetDefault<UEgnisRewardSettings>();
			for (const FHeroRuntimeData& Hero : Run->GetUnlockedHeroes())
			{
				if (HealSettings->bHealRandomOnlyHurt)
				{
					if (Hero.HealthFraction >= 1.f) continue; // a tope de vida
					if (Hero.HealthFraction <= 0.f && !HealSettings->bHealCanReviveFallen) continue; // caido sin permiso para revivir
				}
				Candidates.Add(Hero.HeroId);
			}
			if (Candidates.Num() == 0)
			{
				UE_LOG(LogEgnisEventActions, Log, TEXT("Heal %s: no hay ningun heroe herido que curar."), *Target);
				return false;
			}
			const int32 Wanted = bAll ? Candidates.Num() : Count;
			for (int32 Pick = 0; Pick < Wanted && Candidates.Num() > 0; ++Pick)
			{
				const int32 At = FMath::RandRange(0, Candidates.Num() - 1);
				Heroes.Add(Candidates[At]);
				Candidates.RemoveAtSwap(At);
			}
		}
		else
		{
			const FName HeroId = ResolveHeroId(Run, Target);
			if (HeroId.IsNone())
			{
				UE_LOG(LogEgnisEventActions, Warning, TEXT("Heal: objetivo desconocido '%s' (los cultos no se curan, usa un heroe)."), *Target);
				return false;
			}
			Heroes.Add(HeroId);
		}

		bool bAnyHealed = false;
		for (const FName& HeroId : Heroes)
		{
			bAnyHealed |= Run->HealHero(HeroId, Flat, Percent, bFull);
		}
		if (Heroes.Num() == 1)
		{
			GLastBuffHero = Heroes[0]; // para que previousCharacter funcione tras un Heal
		}
		if (!bAnyHealed)
		{
			return false;
		}
	}
	else if (Command.Equals(TEXT("CombatHazard"), ESearchCase::IgnoreCase) && Tokens.Num() >= 3)
	{
		// CombatHazard <Objetivo> <Entorno>=<Valor> [x<Combates>]
		// Como CombatEnv, pero con valor: Geyser=dano, Fog=rango que se resta, EvilRain=dano por turno.
		// Objetivo y xN no se usan (un combate de evento es un solo combate y el entorno afecta a todos).
		UEventCombatSubsystem* EventCombat = GI->GetSubsystem<UEventCombatSubsystem>();
		if (!EventCombat)
		{
			return false;
		}
		FString HazardName, HazardValue;
		if (!Tokens[2].Split(TEXT("="), &HazardName, &HazardValue))
		{
			HazardName = Tokens[2];
		}
		if (HazardName.IsEmpty())
		{
			return false;
		}
		if (UCombatEnvironmentSubsystem::ParseEnvironment(FName(*HazardName)) == ECombatEnvironment::Other)
		{
			UE_LOG(LogEgnisEventActions, Warning, TEXT("CombatHazard: '%s' no es un entorno con efecto."), *HazardName);
		}
		EventCombat->SetEnvironment(FName(*HazardName), HazardValue.IsEmpty() ? -1.f : FCString::Atof(*HazardValue));
	}
	else if (Command.Equals(TEXT("StartCombat"), ESearchCase::IgnoreCase)
		|| Command.Equals(TEXT("OnWin"), ESearchCase::IgnoreCase)
		|| Command.Equals(TEXT("OnLose"), ESearchCase::IgnoreCase)
		|| Command.Equals(TEXT("CombatEnv"), ESearchCase::IgnoreCase))
	{
		// StartCombat [ClaveDeNivel]    -> al acabar el dialogo se abre un combate (nivel por defecto si no hay clave)
		// OnWin <accion>                -> accion que se ejecuta si se gana ese combate (puede haber varias)
		// OnLose <accion>               -> accion que se ejecuta si se pierde
		// CombatEnv <Nombre>            -> entorno del combate (Geiser, Fog, EvilRain...); el combate lo lee con GetEnvironment()
		UEventCombatSubsystem* EventCombat = GI->GetSubsystem<UEventCombatSubsystem>();
		if (!EventCombat)
		{
			return false;
		}

		if (Command.Equals(TEXT("StartCombat"), ESearchCase::IgnoreCase))
		{
			EventCombat->RequestCombat(Arg.IsEmpty() ? NAME_None : FName(*Arg));
		}
		else if (Command.Equals(TEXT("CombatEnv"), ESearchCase::IgnoreCase))
		{
			if (Arg.IsEmpty())
			{
				return false;
			}
			EventCombat->SetEnvironment(FName(*Arg));
		}
		else
		{
			// Lo que va despues de OnWin / OnLose es una accion completa, tal cual
			const FString Inner = Action.TrimStartAndEnd().Mid(Command.Len()).TrimStartAndEnd();
			if (Inner.IsEmpty())
			{
				return false;
			}
			if (Command.Equals(TEXT("OnWin"), ESearchCase::IgnoreCase))
			{
				EventCombat->AddWinAction(Inner);
			}
			else
			{
				EventCombat->AddLoseAction(Inner);
			}
		}
	}
	else
	{
		UE_LOG(LogEgnisEventActions, Log, TEXT("Accion '%s' sin implementar (se ignora)."), *Action);
		return false;
	}

	UE_LOG(LogEgnisEventActions, Log, TEXT("Accion ejecutada: %s"), *Action);
	return true;
}

// Para probar sin tocar el Sheet: Egnis.Event.Action AddBones 3
static FAutoConsoleCommandWithWorldAndArgs GEgnisEventActionCmd(
	TEXT("Egnis.Event.Action"),
	TEXT("Ejecuta una accion de evento sobre la run. Ej: Egnis.Event.Action AddBones 3"),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
	{
		UEgnisEventActions::ExecuteAction(World, FString::Join(Args, TEXT(" ")));
	}));
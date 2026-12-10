#include <stdio.h>
#include "Game.h"
#include "fileMgr.h"
#include "FileLoader.h"
#include "localisation.h"
#include "Pad.h"
#include "player.h"
#include "World.h"
#include "Renderer.h"
#include "Camera.h"
#include "Pools.h"
#include "Timer.h"
#include "Clock.h"
#include "Stats.h"
#include "Wanted.h"
#include "user.h"
#include "zones.h"
#include "ropes.h"
#include "Fire.h"
#include "TimeCycle.h"
#include "LoadMonitor.h"
#include "../Animation/AnimManager.h"
#include "../Animation/AnimBlendHierarchy.h"
#include "../Animation/CutsceneMgr.h"
#include "../Audio/AudioEngine.h"
#include "../Audio/audiozones.h"
#include "../Collision/ColAccel.h"
#include "../Collision/ColModel.h"
#include "../Collision/Collision.h"
#include "../Collision/TempColModels.h"
#include "../Control/bridge.h"
#include "../Control/carctrl.h"
#include "../Control/cheat.h"
#include "../Control/conversations.h"
#include "../Control/darkel.h"
#include "../Control/entryexits.h"
#include "../Control/gamelogic.h"
#include "../Control/gangwars.h"
#include "../Control/garages.h"
#include "../Control/pathfind.h"
#include "../Control/pickups.h"
#include "../Control/record.h"
#include "../Control/restart.h"
#include "../Control/roadblocks.h"
#include "../Control/script.h"
#include "../Control/setpieces.h"
#include "../Control/shopping.h"
#include "../Control/stuntjump.h"
#include "../Control/tag.h"
#include "../Effects/fx.h"
#include "../Event/Events.h"
#include "../FrontEnd/Frontend.h"
#include "../FrontEnd/HID.h"
#include "../FrontEnd/MobileMenu.h"
#include "../FrontEnd/MobileSettings.h"
#include "../FrontEnd/Radar.h"
#include "../FrontEnd/TouchInterface.h"
#include "../FrontEnd/hud.h"
#include "../FrontEnd/loadingscreen.h"
#include "../FrontEnd/menusystem.h"
#include "../Interiors/InteriorManager.h"
#include "../ModelInfo/ModelInfo.h"
#include "../ModelInfo/AtomicModelInfo.h"
#include "../ModelInfo/VehicleModelInfo.h"
#include "../Objects/BreakObject.h"
#include "../Objects/ProcObjects.h"
#include "../Peds/Gangs.h"
#include "../Peds/Ped.h"
#include "../Peds/PedAttractor.h"
#include "../Peds/PedGroup.h"
#include "../Peds/PedIntelligence.h"
#include "../Peds/PedType.h"
#include "../Peds/PopCycle.h"
#include "../Peds/population.h"
#include "../Pipes/CarFXRenderer.h"
#include "../Pipes/CustomBuildingRenderer.h"
#include "../Pipes/PC_GrassRenderer.h"
#include "../Pipes/PC_PlantsMgr.h"
#include "../Ragdoll/BoneNode.h"
#include "../Ragdoll/IKChain.h"
#include "../Renderer/Coronas.h"
#include "../Renderer/CustomCarPlateMgr.h"
#include "../Renderer/CustomRoadsignMgr.h"
#include "../Renderer/Draw.h"
#include "../Renderer/PlayerSkin.h"
#include "../Renderer/PostEffects.h"
#include "../Renderer/RealTimeShadow.h"
#include "../Renderer/Shadows.h"
#include "../Renderer/Streaming.h"
#include "../Renderer/birds.h"
#include "../Renderer/clouds.h"
#include "../Renderer/fluff.h"
#include "../Renderer/font.h"
#include "../Renderer/glass.h"
#include "../Renderer/mblur.h"
#include "../Renderer/skidmarks.h"
#include "../Renderer/specialfx.h"
#include "../Renderer/sprite2d.h"
#include "../Renderer/watercannon.h"
#include "../Renderer/weather.h"
#include "../Renderer/windmodifiers.h"
#include "../Renderer/zonecull.h"
#include "../RwStuff/MemoryMgr.h"
#include "../RwStuff/TxdStore.h"
#include "../RwStuff/VisibilityPlugins.h"
#include "../RwStuff/setup.h"
#include "../SaveLoad/GenericGameStorage.h"
#include "../Task/TaskAttack.h"
#include "../Task/TaskBasic.h"
#include "../Task/TaskJumpFall.h"
#include "../Task/cover.h"
#include "../Text/messages.h"
#include "../Text/text.h"
#include "../Vehicles/Heli.h"
#include "../Vehicles/Planes.h"
#include "../Vehicles/Vehicle.h"
#include "../Vehicles/WaterCreatures.h"
#include "../Vehicles/WaterLevel.h"
#include "../Vehicles/cargen.h"
#include "../Vehicles/cranes.h"
#include "../Vehicles/train.h"
#include "../Weapons/Weapon.h"
#include "../Weapons/WeaponEffects.h"
#include "../Buildings/Building.h"
#include "Dummy.h"
#include "../../RWMBR/SDK/src/texdb/batexdb.h"
#include "../../RWMBR/SDK/world/baworld.h"
#include "../../RWMBR/SDK/world/baworobj.h"

class CAutomobile;
class CBoat;

// Which headers declare these isn't in the DWARF
extern bool gbLARiots;
extern bool gbLARiots_NoPoliceCars;
extern "C" int skipFirstMissionSave;
void Menu_ApplyAudioSettings();
bool CdStreamInit(int32 numChannels);
void CdStreamShutdown();
void CdStreamRemoveImages();
void DestroyDebugFont();
void LightsDestroy(RpWorld *pWorld);
void CameraDestroy(RwCamera *pCamera);
void LoadingScreen(const char *pMsg1, const char *pMsg2, const char *pMsg3);

uint8 CGame::bMissionPackGame;
eLevelName CGame::currLevel;
eVisibleArea CGame::currArea;
char CGame::aDatFile[32];
extern "C" CAutomobile *gpCar;
CAutomobile *gpCar;
extern "C" CBoat *gpBoat;
CBoat *gpBoat;
extern "C" int32 gameTxdSlot;
int32 gameTxdSlot;
RwMatrix *CGame::m_pWorkingMatrix1;
RwMatrix *CGame::m_pWorkingMatrix2;

static int32 gNumMemMoved;

bool CGame::InitialiseOnceBeforeRW()
{
    CMemoryMgr::Init();
    MobileSettings::Initialize();
    CLocalisation::Initialise();
    CFileMgr::Initialise();
    CdStreamInit(5);
    CPad::Initialise();
    return true;
}

void CGame::ShutdownRenderWare()
{
    int32 i;

    RwMatrixDestroy(m_pWorkingMatrix1);
    RwMatrixDestroy(m_pWorkingMatrix2);

    CLoadingScreen::Shutdown(false);
    CHud::Shutdown();
    CFont::Shutdown();

    for (i = 0; i < 2; i++)
        CWorld::Players[i].DeletePlayerSkin();

    CPlayerSkin::Shutdown();
    DestroyDebugFont();
    LightsDestroy(Scene.world);

    CVisibilityPlugins::Shutdown();

    RpWorldRemoveCamera(Scene.world, Scene.camera);

    RpWorldDestroy(Scene.world);
    CameraDestroy(Scene.camera);
    Scene.world = NULL;
    Scene.camera = NULL;

    while (TextureDatabaseRuntime::loaded.n())
    {
        TextureDatabaseRuntime::loaded[0]->Unload();
        TextureDatabaseRuntime::loaded.Remove(0);
    }

    CPostEffects::Close();
}

void CGame::FinalShutdown()
{
    ThePaths.Shutdown();
    CTempColModels::Shutdown();
    CTxdStore::Shutdown();
    CPedStats::Shutdown();
    TheText.Unload(false);
    CdStreamShutdown();
}

#ifdef GTASA_FLOWNET
extern "C" {
int FlowNetState(void);
void FlowNetLog(const char *msg);
}
#endif

bool CGame::Initialise(const char *pDatFile)
{
#ifdef GTASA_FLOWNET
#define FLOW_STEP(msg)                \
    do                                \
    {                                 \
        if (FlowNetState() != 0)      \
            FlowNetLog(msg);          \
    } while (0)
#else
#define FLOW_STEP(msg) ((void)0)
#endif
    FLOW_STEP("Initialise: Init1");
    Init1(pDatFile);

    CColAccel::startCache();

    FLOW_STEP("Initialise: LoadLevel DEFAULT.DAT");
    CFileLoader::LoadLevel("DATA\\DEFAULT.DAT");
    FLOW_STEP("Initialise: LoadLevel GTA.DAT");
    CFileLoader::LoadLevel(pDatFile);

    CColAccel::endCache();

    FLOW_STEP("Initialise: Init2");
    Init2(pDatFile);

    LoadingScreen("Loading the Game", "Start script", NULL);

    FLOW_STEP("Initialise: start script");
    CTheScripts::StartTestScript();
    skipFirstMissionSave = true;
    CTheScripts::Process();
    skipFirstMissionSave = false;

    FLOW_STEP("Initialise: camera");
    TheCamera.Process();

    FLOW_STEP("Initialise: Init3");
    Init3(pDatFile);

    FLOW_STEP("Initialise: done");
    return true;
}

bool CGame::Shutdown()
{
    g_breakMan.Exit();
    g_interiorMan.Exit();
    g_procObjMan.Exit();
    g_waterCreatureMan.Exit();

    CPlantMgr::Shutdown();
    CGrassRenderer::Shutdown();

    CRopes::Shutdown();
    CVehicleRecording::ShutDown();

    CTrain::Shutdown();

    CBirds::Shutdown();

    CSpecialFX::Shutdown();
    CGarages::Shutdown();

    CStuntJumpManager::Shutdown();
    CMovingThings::Shutdown();

    CWeapon::ShutdownWeapons();
    CPedType::Shutdown();

    for (Int32 C = 0; C < 2; C++)
    {
        if (CWorld::Players[C].pPed)
        {
            CWorld::Remove(CWorld::Players[C].pPed);
            delete CWorld::Players[C].pPed;
            CWorld::Players[C].pPed = NULL;
        }
        CWorld::Players[C].Clear();
    }

    CRenderer::Shutdown();
    CWorld::ShutDown();

    CEntryExitManager::Shutdown();

    g_fx.Exit();

    g_boneNodeMan.Exit();
    g_ikChainMan.Exit();

    g_realTimeShadowMan.Exit();

    CModelInfo::ShutDown();
    CAnimManager::Shutdown();
    CCutsceneMgr::Shutdown();
    CVehicleModelInfo::DeleteVehicleColourTextures();
    CVehicleModelInfo::ShutdownEnvironmentMaps();
    CRadar::Shutdown();
    CTouchInterface::DeleteAll();
    CStreaming::Shutdown();
    CTxdStore::GameShutdown();

    CCollision::Shutdown();

    CWaterLevel::Shutdown();

    CClouds::Shutdown();
    CShadows::Shutdown();
    CCoronas::Shutdown();
    CSkidmarks::Shutdown();
    CWeaponEffects::Shutdown();
    CTimeCycle::Shutdown();
    CCover::CleanUpForShutdown();

    CPedGroups::CleanUpForShutDown();
    CTaskSequences::CleanUpForShutdown();

    CInformGroupEventQueue::Flush();
    CInformFriendsEventQueue::Flush();

    CPools::ShutDown();

    CCarFXRenderer::Shutdown();

    CCustomBuildingRenderer::Shutdown();

    CVehicleModelInfo::ShutdownLightTexture();

    CVehicle::Shutdown();

    CCarFXRenderer::Shutdown();

    CCustomCarPlateMgr::Shutdown();
    CCustomRoadsignMgr::Shutdown();

    CHud::ReInitialise();

    CTxdStore::RemoveTxdSlot(gameTxdSlot);

    CTxdStore::RemoveTxdSlot(CTxdStore::FindTxdSlot("particle"));

    CTaskSimpleFight::Shutdown();
    CTaskSimpleClimb::Shutdown();
    CPedAttractor::Shutdown();
    CTheScripts::Shutdown();

    CMBlur::MotionBlurClose();
    CdStreamRemoveImages();

    return true;
}

void CGame::ReInitGameObjectVariables()
{
    TheCamera.Init();

    CGameLogic::InitAtStartOfGame();
    CGangWars::InitAtStartOfGame();

    CWanted::InitialiseStaticVariables();

    TheCamera.Init();
    TheCamera.SetRwCamera(Scene.camera);

    CSkidmarks::Clear();
    CWeather::Init();
    CCover::Init();
    CUserDisplay::Init();
    CMessages::Init();

    CRestart::Initialise();
    CPostEffects::EffectsOff();

    CWorld::bDoingCarCollisions = false;

    CHud::ReInitialise();

    CRadar::Initialise();

    CCarCtrl::ReInit();
    ThePaths.ReInit();

    CTimeCycle::Initialise(false);

    CPopCycle::Initialise();

    CDraw::SetFOV(120.0f, false);

    CDraw::SetLODDistance(500.0f);
    currArea = AREA_MAIN_MAP;

    CPed::Initialise();

    CWeapon::InitialiseWeapons();

    CPopulation::Initialise();

    for (Int16 C = 0; C < 2; C++)
        CWorld::Players[C].Clear();

    CWorld::PlayerInFocus = 0;

    CGlass::Init();
    gbLARiots = gbLARiots_NoPoliceCars = false;

    CTheScripts::Init();

    CMenuSystem::Initialise();

    CGangs::Initialise();

    CTimer::Initialise();

    CClock::Initialise(1000);
    CTheCarGenerators::Init();

    CHeli::InitHelis();
    CMovingThings::Init();
    CDarkel::Init();

    CStats::Init();

    CGarages::Init_AfterRestart();
    CRoadBlocks::Init();
    CStreaming::DisableCopBikes(false);

    CSpecialFX::Init();
    CRopes::Init();
    CWaterCannons::Init();

    CDecisionMakerTypesFileLoader::ReStart();
    CVehicleRecording::Init();
    gFireManager.Init();
    g_interiorMan.Init();
    g_procObjMan.Init();
    g_waterCreatureMan.Init();
    g_realTimeShadowMan.Init();
    CStreaming::RemoveInappropriatePedModels();

    AudioEngine.ResetStatistics();

    if (!gMobileMenu.WantsToLoad)
    {
        CCranes::InitCranes();

        CTheScripts::StartTestScript();
        CTheScripts::Process();

        TheCamera.Process();
        CTrain::InitTrains();
    }

    CPad::GetPad(0)->Clear(true, true);
    CPad::GetPad(1)->Clear(true, true);
}

void CGame::ReloadIPLs()
{
}

void CGame::ShutDownForRestart()
{
    CVehicleRecording::ShutDown();

    CMovingThings::Shutdown();

    for (Int16 C = 0; C < 2; C++)
        CWorld::Players[C].Clear();

    for (int32 i = 0; i < 10; i++)
    {
        for (int32 j = 0; j < 10; j++)
        {
            CTheZones::ZonesVisited[i][j] = false;
        }
    }

    CTheScripts::UndoBuildingSwaps();
    CTheScripts::UndoEntityInvisibilitySettings();

    g_interiorMan.Exit();

    g_procObjMan.Exit();

    g_waterCreatureMan.Exit();

    CRopes::Shutdown();
    CWorld::ClearForRestart();

    CGameLogic::ClearSkip(false);
    CTimer::Shutdown();

    CStreaming::ReInit();

    CRadar::RemoveRadarSections();

    FrontEndMenuManager.UnloadTextures();

    CSetPieces::Init();

    CConversations::Clear();
    CPedToPlayerConversations::Clear();

    CPedType::Shutdown();
    CSpecialFX::Shutdown();

    gFireManager.Shutdown();

    g_fx.Reset();
    g_breakMan.ResetAll();

    g_boneNodeMan.Reset();
    g_ikChainMan.Reset();

    g_realTimeShadowMan.Exit();

    CTheZones::ResetZonesRevealed();
    CEntryExitManager::ShutdownForRestart();
    CShopping::ShutdownForRestart();
    CTagManager::ShutdownForRestart();
    CStuntJumpManager::ShutdownForRestart();

    TidyUpMemory(false, false);

    CVehicle::ms_forceVehicleLightsOff = false;
}

void CGame::InitialiseWhenRestarting()
{
    CRect ScreenRect;
    CRGBA ScreenColor(255, 255, 255, 255);
    bool bWrongVersion;

    CTimer::Initialise();

    CEventScanner::m_sDeadPedWalkingTimer = 0;

    if (gMobileMenu.WantsToLoad)
    {
        CLoadingScreen::Pump();

        CGenericGameStorage::RestoreForStartLoad();

        CStreaming::RemoveBigBuildings();
    }

    ReInitGameObjectVariables();

    CTimeCycle::InitForRestart();

    CWeaponEffects::Init();

    CPlane::InitPlaneGenerationAndRemoval();

    if (gMobileMenu.WantsToLoad)
    {
        CLoadingScreen::Pump();

        gMobileMenu.WantsToLoad = false;
        CGenericGameStorage::InitRadioStationPositionList();

        if (CGenericGameStorage::GenericLoad(bWrongVersion))
        {
            CTrain::InitTrains();
        }
        else
        {
            int i;
            const int WaitLoopNumIterations = 50;
            for (i = 0; i < WaitLoopNumIterations; i++)
            {
                if (bWrongVersion)
                    FrontEndMenuManager.MessageScreen("FES_LOC", true, false);
                else
                    FrontEndMenuManager.MessageScreen("FED_LFL", true, false);
            }

            TheCamera.SetFadeColour(0, 0, 0);

            ShutDownForRestart();
            CTimer::Stop();
            CTimer::Initialise();
            gMobileMenu.WantsToLoad = false;

            ReInitGameObjectVariables();
            currLevel = LEVEL_GENERIC;
            bMissionPackGame = 0;
            CCollision::SortOutCollisionAfterLoad();

            if (CGenericGameStorage::GetStorageFailed())
            {
                CGenericGameStorage::SetStorageFailed(false);
                gMobileMenu.LoadFailed();
            }
        }
    }

    CTimer::Update();

    AudioEngine.ResetSoundEffects();
    AudioEngine.Restart();

    Menu_ApplyAudioSettings();
}

#ifdef GTASA_FLOWNET
// Flow (Phase 2C): the network library tells us where the server wants the player, we report the player's on-foot state back.
extern "C" {
int FlowNetPollWorld(int *type, float *f4, int *i2);
void FlowNetSetOnFoot(int lr, int ud, int keys, const float *pos3, const float *quat4, int health, int armour, int weapon, int special, const float *speed3);
int FlowNetIsSpawned(void);
int FlowNetState(void);
void FlowNetLog(const char *msg);
}

static void FlowBridgeProcess()
{
    CPlayerPed *ped = FindPlayerPed(-1);
    if (!ped)
        return;
    CPad *pad = ped->GetPadFromPlayer();
    int type = 0, i2[2] = {0, 0};
    float f[4] = {0, 0, 0, 0};
    while (FlowNetPollWorld(&type, f, i2))
    {
        static int flowEvLogged = 0;
        if (flowEvLogged++ < 40)
        {
            char b[120];
            snprintf(b, sizeof b, "event %d: %.1f %.1f %.1f %.1f / %d", type, f[0], f[1], f[2], f[3], i2[0]);
            FlowNetLog(b);
        }
        switch (type)
        {
        case 1:  // spawn info: put the player at the spawn point
            if (f[0] != 0.0f || f[1] != 0.0f || f[2] != 0.0f)  // 0 0 0: the gamemode moves us itself after the spawn
            {
                ped->Teleport(CVector(f[0], f[1], f[2]), false);
                ped->SetHeading(f[3] * 0.017453292f);
            }
            break;
        case 2:  // SetPlayerPos
            ped->Teleport(CVector(f[0], f[1], f[2]), false);
            break;
        case 3:  // SetPlayerFacingAngle (degrees)
            ped->SetHeading(f[0] * 0.017453292f);
            break;
        case 4:  // TogglePlayerControllable
            if (pad)
            {
                if (i2[0])
                    pad->EnableControlsPedCode();
                else
                    pad->DisableControlsPedCode();
            }
            break;
        case 5:
            ped->m_nHealth = f[0];
            break;
        case 6:
            ped->m_nArmour = f[0];
            break;
        default:
            break;
        }
    }
    if (!FlowNetIsSpawned())
        return;

    // SA-MP keys: crouch 2, fire 4, sprint 8, jump 32. Analog: -128..128
    int keys = 0, lr = 0, ud = 0;
    if (pad)
    {
        lr = pad->GetPedWalkLeftRight();
        ud = pad->GetPedWalkUpDown();
        if (pad->GetDuck())
            keys |= 2;
        if (pad->GetSprint(0))
            keys |= 8;
        if (pad->GetJump())
            keys |= 32;
    }
    const CVector &pos = ped->GetPosition();
    const float posA[3] = {pos.x, pos.y, pos.z};
    const float half = ped->GetHeading() * 0.5f;
    const float quat[4] = {cosf(half), 0.0f, 0.0f, sinf(half)};  // w x y z: a turn around Z
    const CVector &mv = ped->GetMoveSpeed();
    const float speedA[3] = {mv.x, mv.y, mv.z};
    static bool flowSaidSync = false;
    if (!flowSaidSync)
    {
        flowSaidSync = true;
        FlowNetLog("first on-foot state handed to the network");
    }
    FlowNetSetOnFoot(lr, ud, keys, posA, quat, (int)ped->GetHealth(), (int)ped->m_nArmour, (int)ped->m_nCurrentWeapon, 0, speedA);
}

// Online mode: once the server spawned us the single-player world is switched off (no scripts, no traffic, no pedestrians,
// no police). The server owns the world; other players and vehicles come from it.
// The server's spawn can arrive while the world is still loading. Only switch the single-player world off once there is a player,
// no cutscene and a few seconds of play: the game's own script creates the player and ends the intro, stopping it earlier hangs the load.
static bool sFlowOnlineReady = false;
static bool FlowOnlineNow()
{
    return sFlowOnlineReady;
}

// once per frame (from FlowOnlineKeep)
static void FlowOnlineUpdate()
{
    static int playingFrames = 0;
    static bool saidProcess = false, saidPlayer = false, saidCutscene = false;
    static int beat = 0;
    if (FlowNetState() != 0 && FlowNetIsSpawned() && FindPlayerPed(-1) && (++beat % 90) == 1)
    {
        CPlayerPed *hp = FindPlayerPed(-1);
        char hb[140];
        snprintf(hb, sizeof hb, "frame %d: pos %.1f %.1f %.1f health %.0f", beat, hp->GetPosition().x, hp->GetPosition().y, hp->GetPosition().z, hp->GetHealth());
        FlowNetLog(hb);
    }
    if (FlowNetState() != 0 && !saidProcess)
    {
        saidProcess = true;
        FlowNetLog("the world is running (CGame::Process)");
    }
    if (!FlowNetIsSpawned())
    {
        sFlowOnlineReady = false;
        return;
    }
    if (sFlowOnlineReady)
        return;
    if (!saidPlayer && FindPlayerPed(-1))
    {
        saidPlayer = true;
        FlowNetLog("the player exists");
    }
    if (CCutsceneMgr::IsCutsceneRunning())
    {
        if (!saidCutscene)
        {
            saidCutscene = true;
            FlowNetLog("an intro cutscene is running (skip it with the on-screen button); the online mode starts after it");
        }
    }
    else if (FindPlayerPed(-1) && ++playingFrames >= 180)
    {
        sFlowOnlineReady = true;
        FlowNetLog("online mode on: single-player world switched off");
    }
}

static void FlowOnlineKeep()
{
    FlowOnlineUpdate();
    static bool wasOnline = false;
    const bool online = FlowOnlineNow();
    if (online && !wasOnline)
    {
        CPopulation::RemoveAllRandomPeds();
        CWorld::ClearCarsFromArea(-4000.0f, -4000.0f, -1000.0f, 4000.0f, 4000.0f, 2000.0f);
    }
    wasOnline = online;
    if (!online)
    {
        if (FlowNetState() != 0)  // joining: an empty street behind the login, the single-player intro keeps running until the spawn
        {
            CPopulation::PedDensityMultiplier = 0.0f;
            CCarCtrl::CarDensityMultiplier = 0.0f;
        }
        return;
    }
    CPopulation::PedDensityMultiplier = 0.0f;
    CPopulation::m_bDontCreateRandomCops = true;
    CPopulation::m_bDontCreateRandomGangMembers = true;
    CCarCtrl::CarDensityMultiplier = 0.0f;
    CTrain::bDisableRandomTrains = true;
    CPlayerPed *ped = FindPlayerPed(-1);
    if (ped && FindPlayerWanted(-1))
        FindPlayerWanted(-1)->SetWantedLevel(0);
}
#else
static inline bool FlowOnlineNow()
{
    return false;
}
#endif

void CGame::Process()
{
    uint32 millisecondTimer;

    CPad::UpdatePads();

    CTouchInterface::Clear();
    CHID::Update();

    g_LoadMonitor.BeginFrame();

    millisecondTimer = CTimer::GetCurrentTimeInMilleseconds();
    CStreaming::Update();
    millisecondTimer = CTimer::GetCurrentTimeInMilleseconds() - millisecondTimer;

    CCutsceneMgr::Update();

    if (!CCutsceneMgr::IsCutsceneProcessing() && !CTimer::m_CodePause)
        gMobileMenu.Update();

    CTheZones::Update();
    CCover::Update();
    CAudioZones::Update(false, TheCamera.GetPosition());

    CWindModifiers::Update();

    if (!CTimer::m_UserPause && !CTimer::m_CodePause)
    {
        CSprite2d::SetRecipNearClip();
        CSprite2d::InitPerFrame();
        CFont::InitPerFrame();

        CCheat::DoCheats();

        CClock::Update();

        CWeather::Update();

        if (!FlowOnlineNow())
            CTheScripts::Process();

        CCollision::Update();

        ThePaths.UpdateStreaming(false);

        if (!FlowOnlineNow())
            CTrain::UpdateTrains();

        CHeli::UpdateHelis();
        CDarkel::Update();

        CSkidmarks::Update();

        CGlass::Update();
        CWanted::UpdateEachFrame();
        CCreepingFire::Update();

        CSetPieces::Update();

        gFireManager.Update();

        if (millisecondTimer < 4)
        {
            millisecondTimer = CTimer::GetCurrentTimeInMilleseconds();
            CPopulation::Update(true);
            if (MobileSettings::Get(MS_Visuals) >= 2)
                CPopulation::Update(true);
            millisecondTimer = CTimer::GetCurrentTimeInMilleseconds() - millisecondTimer;
        }
        else
        {
            CPopulation::Update(false);
        }

        CWeapon::UpdateWeapons();

        if (!CCutsceneMgr::IsCutsceneRunning() && !FlowOnlineNow())
            CTheCarGenerators::Process();

        CCranes::UpdateCranes();

        CClouds::Update();

        CMovingThings::Update();
        CWaterCannons::Update();

        CUserDisplay::Process();

        CWorld::Process();
#ifdef GTASA_FLOWNET
        FlowBridgeProcess();
        FlowOnlineKeep();
#endif

        static int eOldMode = -1;
        int eMode = MobileSettings::Get(MS_Traffic);
        switch (eMode)
        {
        // an empty case: it puts the cases' literal pool entries in the original's order (lines 1752-1753 are free)
        case 3:
            break;
        case 1:
        {
            Int32 TotalCarsOnMap;
            CCarCtrl::CarDensityMultiplier = 0.5f;
            break;
        }
        case 2:
            if (eOldMode != 2)
                CCarCtrl::CarDensityMultiplier = 1.0f;
            break;
        case 0:
            if (eOldMode != 0)
                CCarCtrl::CarDensityMultiplier = 1.0f;
            break;
        }
        eOldMode = eMode;

        static bool bCpraceActive = false;
        static bool bHeist4Active = false;

        if (CTheScripts::IsPlayerOnAMission())
        {
            if (!strcmp(CTheScripts::pActiveScripts->ScriptName, "cprace"))
                bCpraceActive = true;
            if (!strcmp(CTheScripts::pActiveScripts->ScriptName, "heist4"))
                bHeist4Active = true;
        }
        else
        {
            bCpraceActive = false;
            bHeist4Active = false;
        }

        if (bCpraceActive == true)
            CCarCtrl::CarDensityMultiplier = 0.75f;
        if (bHeist4Active)
            CCarCtrl::CarDensityMultiplier = 1.0f;

        g_LoadMonitor.EndFrame();

        if (!CTimer::bSkipProcessThisFrame)
        {
            CPickups::Update();
            CCarCtrl::PruneVehiclesOfInterest();

            CGarages::Update();
            CEntryExitManager::Update();
            CStuntJumpManager::Update();
            CBirds::Update();

            CSpecialFX::Update();
            CRopes::Update();
        }

        CPostEffects::Update();

        CTimeCycle::Update();
        CPopCycle::Update();

        if (g_InterestingEvents.IsActive())
            g_InterestingEvents.ScanForNearbyEntities();

        TheCamera.Process();

        CCullZones::Update();

        if (!FlowOnlineNow())
        {
            CGameLogic::Update();
            CGangWars::Update();
        }

        CConversations::Update();
        CPedToPlayerConversations::Update();

        CBridge::Update();

        CCoronas::DoSunAndMoon();
        CCoronas::Update();

        CShadows::UpdatePermanentShadows();

        CPlantMgr::Update(TheCamera.GetPosition());

        CCustomBuildingRenderer::Update();

        if (millisecondTimer < 4 && !FlowOnlineNow())
            CCarCtrl::GenerateRandomCars();

        if (!FlowOnlineNow())
            CRoadBlocks::GenerateRoadBlocks();
        CCarCtrl::RemoveDistantCars();
        CCarCtrl::RemoveCarsIfThePoolGetsFull();

        g_fx.Update(TheCamera.m_pRwCamera, CTimer::GetTimeStepInSeconds());

        g_breakMan.Update(CTimer::ms_fTimeStep);

        g_interiorMan.Update();

        g_procObjMan.Update();

        g_waterCreatureMan.Update(CTimer::GetTimeStepInSeconds());
    }

    if (CTimer::m_UserPause || CTimer::m_CodePause)
    {
        if (!gMobileMenu.IsActive())
            TheCamera.Process();

        CHeli::UpdateHelis();
    }

    CCheat::ProcessAllCheats();

    CWaterLevel::PreRenderWater();
}

void CGame::GenerateTempPedAtStartOfNetworkGame()
{
}

bool MoveMem(void **ppMem)
{
    void *pNewMem;

    if (*ppMem)
    {
        gNumMemMoved++;
        pNewMem = CMemoryMgr::MoveMemory(*ppMem);
        if (pNewMem != *ppMem)
        {
            *ppMem = pNewMem;
            return true;
        }
    }
    return false;
}

bool MoveColModelMemory(CColModel &colModel, bool bQuit)
{
    CCollisionData *pColData = colModel.GetCollisionData();

    if (pColData == NULL)
        return false;

    if (colModel.m_useSingleAlloc)
    {
        CCollisionData *pNewColData = (CCollisionData *)CMemoryMgr::MoveMemory(pColData);
        if (pColData != pNewColData)
        {
            // the arrays live in the same block (m_useSingleAlloc): move their pointers with it
            int32 offset = (uint8 *)pNewColData - (uint8 *)pColData;
            colModel.m_pColData = pNewColData;

            if (pNewColData->m_pSphereArray)
                pNewColData->m_pSphereArray = (CColSphere *)((uint8 *)pNewColData->m_pSphereArray + offset);
            if (pNewColData->m_pBoxArray)
                pNewColData->m_pBoxArray = (CColBox *)((uint8 *)pNewColData->m_pBoxArray + offset);
            if (pNewColData->m_pLineArray)
                pNewColData->m_pLineArray = (CColLine *)((uint8 *)pNewColData->m_pLineArray + offset);
            if (pNewColData->m_pTriCompressedVectorArray)
                pNewColData->m_pTriCompressedVectorArray =
                    (CollisionVector *)((uint8 *)pNewColData->m_pTriCompressedVectorArray + offset);
            if (pNewColData->m_pTriangleArray)
                pNewColData->m_pTriangleArray = (CColTriangle *)((uint8 *)pNewColData->m_pTriangleArray + offset);

            if (pNewColData->m_pTrianglePlaneArray)
            {
                CLink<CCollisionData *> *pLink = pNewColData->GetLinkPtr();
                pLink->item = pNewColData;
            }
            pColData = pNewColData;
            if (bQuit)
                return true;
        }
    }
    else
    {
        if (MoveMem((void **)&pColData->m_pSphereArray) && bQuit)
            return true;
        if (MoveMem((void **)&pColData->m_pLineArray) && bQuit)
            return true;
        if (MoveMem((void **)&pColData->m_pBoxArray) && bQuit)
            return true;
        if (MoveMem((void **)&pColData->m_pTriCompressedVectorArray) && bQuit)
            return true;
        if (MoveMem((void **)&pColData->m_pTriangleArray) && bQuit)
            return true;
    }

    return MoveMem((void **)&pColData->m_pTrianglePlaneArray) && bQuit;
}

RpGeometry *MoveGeometryMemory(RpGeometry *pGeom)
{
    RpGeometry *pNewGeom = (RpGeometry *)CMemoryMgr::MoveMemory(pGeom);
    int32 offset;

    if (pNewGeom != pGeom)
    {
        offset = (u_native)pNewGeom - (u_native)pGeom;

        if (pNewGeom->triangles)
            pNewGeom->triangles = (RpTriangle *)((u_native)pNewGeom->triangles + offset);
        if (pNewGeom->preLitLum)
            pNewGeom->preLitLum = (RwRGBA *)((u_native)pNewGeom->preLitLum + offset);
        if (pNewGeom->texCoords[0])
            pNewGeom->texCoords[0] = (RwTexCoords *)((u_native)pNewGeom->texCoords[0] + offset);
        if (pNewGeom->texCoords[1])
            pNewGeom->texCoords[1] = (RwTexCoords *)((u_native)pNewGeom->texCoords[1] + offset);
        pNewGeom->morphTarget->parentGeom = pNewGeom;
        return pNewGeom;
    }
    return NULL;
}

bool TidyUpModelInfo2(CEntity *pEntity, bool bQuit)
{
    CAtomicModelInfo *pModelInfo = CModelInfo::GetModelInfo(pEntity->GetModelIndex())->AsAtomicModelInfoPtr();
    if (pModelInfo == NULL)
        return false;

    RpAtomic *pAtomic;
    if (pModelInfo->GetNumRefs() > 1)
        return false;

    pAtomic = pModelInfo->GetAtomic();
    RpAtomic *pLodAtomic = (RpAtomic *)pEntity->GetRwObject();
    RpGeometry *pGeom = MoveGeometryMemory(pAtomic->geometry);
    if (pGeom)
    {
        if (pLodAtomic->geometry == pAtomic->geometry)
            pLodAtomic->geometry = pGeom;
        pAtomic->geometry = pGeom;
        if (bQuit)
            return true;
    }
    return false;
}

void CGame::DrasticTidyUpMemory(bool bWait)
{
    static bool bInside = false;
    bool bRemoveCollision = false;  // unused
    bool bRemoveBigBuildings = false;  // unused

    if (bInside)
        return;
    bInside = true;

    CTimer::Suspend();

    TidyUpMemory(false, false);

    CStreaming::LoadAllRequestedModels(false);

    CTimer::Resume();
    bInside = false;
}

void CGame::TidyUpMemory(bool bMoveTextures, bool bWait)
{
    int32 i, j;

    CTimer::Suspend();

    CBuildingPool &pool = CPools::GetBuildingPool();
    CBuilding *pBuilding;
    i = pool.GetSize();
    while (i--)
    {
        pBuilding = pool.GetSlot(i);
        if (pBuilding && pBuilding->GetRwObject())
            TidyUpModelInfo2(pBuilding, false);
    }

    CDummyPool &pool2 = CPools::GetDummyPool();
    CDummy *pDummy;
    j = pool2.GetSize();
    while (j--)
    {
        pDummy = pool2.GetSlot(j);
        if (pDummy && pDummy->GetRwObject())
            TidyUpModelInfo2(pDummy, false);
    }

    CTimer::Resume();
}

void CGame::ProcessTidyUpMemory()
{
    int32 modelIndex;
    static int32 animIndex = 0;
    int32 txdIndex;
    static int32 buildingIndex = 0;
    static int32 dummyIndex = 0;
    CBaseModelInfo *pModelInfo;
    CAnimBlendHierarchy *pAnim;
    RwTexDictionary *pTxd;
    int32 i, j;
    bool hasMoved = false;  // unused

    gNumMemMoved = 0;

    for (i = 0; i < 10; i++)
    {
        CBuildingPool &pool = CPools::GetBuildingPool();
        CBuilding *pBuilding;

        int32 count = 0;
        do
        {
            pBuilding = pool.GetSlot(buildingIndex++);
            if (buildingIndex >= pool.GetSize())
                buildingIndex = 0;
            count++;
            if (count > 1000)
                break;
        } while (pBuilding == NULL || pBuilding->GetRwObject() == NULL);
        if (count > 1000)
            break;

        TidyUpModelInfo2(pBuilding, false);
    }

    for (j = 0; j < 10; j++)
    {
        CDummyPool &pool = CPools::GetDummyPool();
        CDummy *pDummy;

        int32 count = 0;
        do
        {
            pDummy = pool.GetSlot(dummyIndex++);
            if (dummyIndex >= pool.GetSize())
                dummyIndex = 0;
            count++;
            if (count > 1000)
                break;
        } while (pDummy == NULL || pDummy->GetRwObject() == NULL);
        if (count > 1000)
            break;

        TidyUpModelInfo2(pDummy, false);
    }

    do
    {
        pAnim = CAnimManager::GetAnimation(animIndex++);
        if (animIndex >= 2500)
            animIndex = 0;
    } while (pAnim == NULL);
    pAnim->MoveMemory();
}

bool CGame::CanSeeOutSideFromCurrArea()
{
    return currArea == AREA_MAIN_MAP;
}

bool CGame::CanSeeWaterFromCurrArea()
{
    return currArea == AREA_MAIN_MAP || currArea == AREA_STRIP_CLUB;
}

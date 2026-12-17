//
// Created by admin on 17.08.2023.
//

#include "editobject.h"
#include <jni.h>
#include "main.h"

#include "../game/game.h"
#include "net/netgame.h"
#include "gui/gui.h"
#include "jniutil.h"

extern CJavaWrapper *pJavaWrapper;
extern UI *pUI;
extern CNetGame *pNetGame;

static uint32_t AbgrToArgb(uint32_t abgr)
{
    uint32_t a = (abgr >> 24) & 0xFFu;
    uint32_t b = (abgr >> 16) & 0xFFu;
    uint32_t g = (abgr >> 8) & 0xFFu;
    uint32_t r = abgr & 0xFFu;
    return (a << 24) | (r << 16) | (g << 8) | b;
}

void CObjectEditor::startEditPlayerAttach(int slot)
{
    if (!pNetGame || !pNetGame->GetPlayerPool() || !pNetGame->GetPlayerPool()->GetLocalPlayer())
        return;
    CPlayerPed* pPed = pNetGame->GetPlayerPool()->GetLocalPlayer()->GetPlayerPed();
    if (!pPed || !pPed->GetAttachedObject(slot)) {
        if (pUI && pUI->chat())
            pUI->chat()->addDebugMessage("Invalid attach slot %d", slot);
        return;
    }
    CObjectEditor::iEditedId = slot;
    CObjectEditor::editType = TYPE_PLAYER_ATTACH;
    CObjectEditor::time = GetTickCount();

    CObjectEditor::showGui();
}

void CObjectEditor::startEditObject(uint16_t objectId, bool isPlayerObj)
{
    if (!pNetGame || !pNetGame->GetObjectPool())
        return;
    auto pObject = pNetGame->GetObjectPool()->GetAt(objectId);
    if (!pObject || !pObject->m_pEntity) {
        if (pUI && pUI->chat())
            pUI->chat()->addDebugMessage("Invalid object id %d", objectId);
        return;
    }
    CObjectEditor::iEditedId = objectId;
    CObjectEditor::bPlayerObj = isPlayerObj;
    CObjectEditor::editType = TYPE_OBJECT;
    CObjectEditor::time = GetTickCount();

    CObjectEditor::showGui();
}

void CObjectEditor::cancelEdit()
{
    CObjectEditor::iEditedId = INVALID_EDITED_SLOT;
    CObjectEditor::editType = TYPE_NONE;
    CObjectEditor::bPlayerObj = false;
    CObjectEditor::bIsToggle = false;
    CObjectEditor::time = 0;
    if (pJavaWrapper)
        pJavaWrapper->HideEditObject();
}

void CObjectEditor::showGui() {
    if (pJavaWrapper)
        pJavaWrapper->ShowEditObject();

    bIsToggle = true;
}


extern "C"
JNIEXPORT void JNICALL
Java_com_samp_mobile_game_ui_AttachEdit_Exit(JNIEnv *env, jobject thiz) {
    int slot = CObjectEditor::iEditedId;
    CObjectEditor::eEditType type = CObjectEditor::editType;
    bool isPlayerObj = CObjectEditor::bPlayerObj;

    CObjectEditor::iEditedId = INVALID_EDITED_SLOT;
    CObjectEditor::editType = CObjectEditor::TYPE_NONE;
    CObjectEditor::bIsToggle = false;
    CObjectEditor::time = 0;

    if (pNetGame && type == CObjectEditor::TYPE_PLAYER_ATTACH) {
        CPlayerPool* pPlayerPool = pNetGame->GetPlayerPool();
        CLocalPlayer* pLocal = pPlayerPool ? pPlayerPool->GetLocalPlayer() : nullptr;
        CPlayerPed* pPlayer = pLocal ? pLocal->GetPlayerPed() : nullptr;
        auto attach = pPlayer ? pPlayer->GetAttachedObject(slot) : nullptr;
        if (attach) {
            CObjectEditor::SendOnEditAttach(
                    CObjectEditor::EDIT_RESPONSE_CANCEL,
                    slot,
                    attach->dwModelId,
                    attach->dwSampBone,
                    attach->vecOffset,
                    attach->vecRotation,
                    attach->vecScale,
                    AbgrToArgb(attach->dwColor[0].ToInt()),
                    AbgrToArgb(attach->dwColor[1].ToInt())
            );
        }
    }

    if (pNetGame && type == CObjectEditor::TYPE_OBJECT && slot >= 0) {
        CObjectPool* pObjectPool = pNetGame->GetObjectPool();
        auto pObject = pObjectPool ? pObjectPool->GetAt(static_cast<OBJECTID>(slot)) : nullptr;
        if (pObject && pObject->m_pEntity) {
            RwMatrix matrix4X4 = pObject->m_pEntity->GetMatrix().ToRwMatrix();
            auto pos = matrix4X4.pos;
            CVector rot{};
            pObject->GetRotation(&rot.x, &rot.y, &rot.z);

            RakNet::BitStream bsSend;
            bsSend.Write((bool)     isPlayerObj);
            bsSend.Write((uint16_t) slot);
            bsSend.Write((uint32_t) CObjectEditor::EDIT_RESPONSE_CANCEL);
            bsSend.Write((float)    pos.x);
            bsSend.Write((float)    pos.y);
            bsSend.Write((float)    pos.z);
            bsSend.Write((float)    rot.x);
            bsSend.Write((float)    rot.y);
            bsSend.Write((float)    rot.z);

            pNetGame->GetRakClient()->RPC(&RPC_EditObject, &bsSend, HIGH_PRIORITY, RELIABLE, 0, false, UNASSIGNED_NETWORK_ID, nullptr);
        }
    }

    if (pJavaWrapper)
        pJavaWrapper->HideEditObject();
}

void CObjectEditor::SendOnEditAttach(int response, int index, int modelid, int bone, CVector offset, CVector rot, CVector scale, uint32_t color1, uint32_t color2){
    if (!pNetGame || !pNetGame->GetRakClient())
        return;

    RakNet::BitStream bsSend;

    bsSend.Write((uint32_t)response);
    bsSend.Write((uint32_t)index);
    bsSend.Write((uint32_t)modelid);
    bsSend.Write((uint32_t)bone);
    bsSend.Write(offset);
    bsSend.Write(rot);
    bsSend.Write(scale);
    bsSend.Write((uint32_t)color1);
    bsSend.Write((uint32_t)color2);

    pNetGame->GetRakClient()->RPC(&RPC_EditAttachedObject, &bsSend, HIGH_PRIORITY, RELIABLE, 0, false, UNASSIGNED_NETWORK_ID, nullptr);
}
extern "C"
JNIEXPORT void JNICALL
Java_com_samp_mobile_game_ui_AttachEdit_AttachClick(JNIEnv *env, jobject thiz, jint button_type,
                                                  jboolean button_id) {
    if (!pNetGame) {
        CObjectEditor::cancelEdit();
        return;
    }

    int slot = CObjectEditor::iEditedId;
    CAttachedPlayerObject* attach = nullptr;
    CObject* pObject = nullptr;

    if (CObjectEditor::editType == CObjectEditor::TYPE_PLAYER_ATTACH) {
        CPlayerPool* pPlayerPool = pNetGame->GetPlayerPool();
        CLocalPlayer* pLocal = pPlayerPool ? pPlayerPool->GetLocalPlayer() : nullptr;
        CPlayerPed* pPlayer = pLocal ? pLocal->GetPlayerPed() : nullptr;
        attach = pPlayer ? pPlayer->GetAttachedObject(slot) : nullptr;
        if (!attach) {
            CObjectEditor::cancelEdit();
            return;
        }
    } else if (CObjectEditor::editType == CObjectEditor::TYPE_OBJECT) {
        CObjectPool* pObjectPool = pNetGame->GetObjectPool();
        pObject = (pObjectPool && slot >= 0) ? pObjectPool->GetAt(static_cast<OBJECTID>(slot)) : nullptr;
        if (!pObject || !pObject->m_pEntity) {
            CObjectEditor::cancelEdit();
            return;
        }
    } else {
        return;
    }

    if (button_type == 0) {
        float value = (button_id) ? (0.006f) : (-0.006f);

        if (CObjectEditor::editType == CObjectEditor::TYPE_PLAYER_ATTACH) {
            attach->vecOffset.z += value;
        } else if (CObjectEditor::editType == CObjectEditor::TYPE_OBJECT) {
            RwMatrix matrix = pObject->m_pEntity->GetMatrix().ToRwMatrix();
            pObject->SetPos(matrix.pos.x + value, matrix.pos.y, matrix.pos.z);
        }
    }

    if (button_type == 1) {
        float value = (button_id) ? (0.006f) : (-0.006f);

        if (CObjectEditor::editType == CObjectEditor::TYPE_PLAYER_ATTACH) {
            attach->vecOffset.x += value;
        } else if (CObjectEditor::editType == CObjectEditor::TYPE_OBJECT) {
            RwMatrix matrix = pObject->m_pEntity->GetMatrix().ToRwMatrix();
            pObject->SetPos(matrix.pos.x, matrix.pos.y, matrix.pos.z + value);
        }
    }
    if (button_type == 2) {
        float value = (button_id) ? (0.006f) : (-0.006f);

        if (CObjectEditor::editType == CObjectEditor::TYPE_PLAYER_ATTACH) {
            attach->vecOffset.y += value;
        } else if (CObjectEditor::editType == CObjectEditor::TYPE_OBJECT) {
            RwMatrix matrix = pObject->m_pEntity->GetMatrix().ToRwMatrix();
            pObject->SetPos(matrix.pos.x, matrix.pos.y + value, matrix.pos.z);
        }
    }
    if (button_type == 3) {
        float value = (button_id) ? (0.006f) : (-0.006f);

        if (CObjectEditor::editType == CObjectEditor::TYPE_PLAYER_ATTACH) {
            attach->vecScale.x += value;
            attach->vecScale.y += value;
            attach->vecScale.z += value;
        }
    }
    if (button_type == 4) {
        float value = (button_id) ? (0.1f) : (-0.1f);

        if (CObjectEditor::editType == CObjectEditor::TYPE_PLAYER_ATTACH) {
            attach->vecRotation.x += value;
        } else if (CObjectEditor::editType == CObjectEditor::TYPE_OBJECT) {
            float x = 0.0f, y = 0.0f, z = 0.0f;
            pObject->GetRotation(&x, &y, &z);
            pObject->InstantRotate(x + value, y, z);
        }
    }
    if (button_type == 5) {
        float value = (button_id) ? (0.1f) : (-0.1f);

        if (CObjectEditor::editType == CObjectEditor::TYPE_PLAYER_ATTACH) {
            attach->vecRotation.y += value;
        } else if (CObjectEditor::editType == CObjectEditor::TYPE_OBJECT) {
            float x = 0.0f, y = 0.0f, z = 0.0f;
            pObject->GetRotation(&x, &y, &z);
            pObject->InstantRotate(x, y + value, z);
        }
    }
    if (button_type == 6) {
        float value = (button_id) ? (1.0f) : (-1.0f);

        if (CObjectEditor::editType == CObjectEditor::TYPE_PLAYER_ATTACH) {
            attach->vecRotation.z += value;
        } else if (CObjectEditor::editType == CObjectEditor::TYPE_OBJECT) {
            float x = 0.0f, y = 0.0f, z = 0.0f;
            pObject->GetRotation(&x, &y, &z);
            pObject->InstantRotate(x, y, z + value);
        }
    }

    if (GetTickCount() - CObjectEditor::time > 250) {
        CObjectEditor::time = GetTickCount();

        if (CObjectEditor::editType == CObjectEditor::TYPE_PLAYER_ATTACH) {
            CObjectEditor::SendOnEditAttach(
                    CObjectEditor::EDIT_RESPONSE_UPDATE,
                    slot,
                    attach->dwModelId,
                    attach->dwSampBone,
                    attach->vecOffset,
                    attach->vecRotation,
                    attach->vecScale,
                    AbgrToArgb(attach->dwColor[0].ToInt()),
                    AbgrToArgb(attach->dwColor[1].ToInt())
            );
        } else if (CObjectEditor::editType == CObjectEditor::TYPE_OBJECT && pObject->m_pEntity) {
            RwMatrix matrix4X4 = pObject->m_pEntity->GetMatrix().ToRwMatrix();
            auto pos = matrix4X4.pos;
            CVector rot{};
            pObject->GetRotation(&rot.x, &rot.y, &rot.z);

            RakNet::BitStream bsSend;
            bsSend.Write((bool) CObjectEditor::bPlayerObj);
            bsSend.Write((uint16_t) slot);
            bsSend.Write((uint32_t) CObjectEditor::EDIT_RESPONSE_UPDATE);
            bsSend.Write((float) pos.x);
            bsSend.Write((float) pos.y);
            bsSend.Write((float) pos.z);
            bsSend.Write((float) rot.x);
            bsSend.Write((float) rot.y);
            bsSend.Write((float) rot.z);

            pNetGame->GetRakClient()->RPC(&RPC_EditObject, &bsSend, HIGH_PRIORITY, RELIABLE, 0,
                                          false, UNASSIGNED_NETWORK_ID, nullptr);
        }
    }
}
extern "C"
JNIEXPORT void JNICALL
Java_com_samp_mobile_game_ui_AttachEdit_Save(JNIEnv *env, jobject thiz) {
    int slot = CObjectEditor::iEditedId;
    CObjectEditor::eEditType type = CObjectEditor::editType;
    bool isPlayerObj = CObjectEditor::bPlayerObj;

    if (pNetGame && type == CObjectEditor::TYPE_PLAYER_ATTACH) {
        CPlayerPool* pPlayerPool = pNetGame->GetPlayerPool();
        CLocalPlayer* pLocal = pPlayerPool ? pPlayerPool->GetLocalPlayer() : nullptr;
        CPlayerPed* pPlayer = pLocal ? pLocal->GetPlayerPed() : nullptr;
        auto attach = pPlayer ? pPlayer->GetAttachedObject(slot) : nullptr;
        if (attach) {
            CObjectEditor::SendOnEditAttach(
                    CObjectEditor::EDIT_RESPONSE_FINAL,
                    slot,
                    attach->dwModelId,
                    attach->dwSampBone,
                    attach->vecOffset,
                    attach->vecRotation,
                    attach->vecScale,
                    AbgrToArgb(attach->dwColor[0].ToInt()),
                    AbgrToArgb(attach->dwColor[1].ToInt())
            );
        }
    } else if (pNetGame && type == CObjectEditor::TYPE_OBJECT && slot >= 0) {
        CObjectPool* pObjectPool = pNetGame->GetObjectPool();
        auto pObject = pObjectPool ? pObjectPool->GetAt(static_cast<OBJECTID>(slot)) : nullptr;
        if (pObject && pObject->m_pEntity) {
            RwMatrix matrix4X4 = pObject->m_pEntity->GetMatrix().ToRwMatrix();
            auto pos = matrix4X4.pos;
            CVector rot{};
            pObject->GetRotation(&rot.x, &rot.y, &rot.z);

            RakNet::BitStream bsSend;
            bsSend.Write((bool)     isPlayerObj);
            bsSend.Write((uint16_t) slot);
            bsSend.Write((uint32_t) CObjectEditor::EDIT_RESPONSE_FINAL);
            bsSend.Write((float)    pos.x);
            bsSend.Write((float)    pos.y);
            bsSend.Write((float)    pos.z);
            bsSend.Write((float)    rot.x);
            bsSend.Write((float)    rot.y);
            bsSend.Write((float)    rot.z);

            pNetGame->GetRakClient()->RPC(&RPC_EditObject, &bsSend, HIGH_PRIORITY, RELIABLE, 0, false, UNASSIGNED_NETWORK_ID, nullptr);
        }
    }

    CObjectEditor::cancelEdit();
}
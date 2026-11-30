"""Writes steam_api.def for the fake: every export of the real steam_api.dll forwards to
steam_api_real.dll, except the ones fake_steam.cpp defines. Usage: gen_def.py <real steam_api.dll>"""
import struct, sys
OWN = {'SteamAPI_ISteamUser_GetSteamID': 'fake_GetSteamID', 'SteamAPI_ISteamUser_BLoggedOn': 'fake_BLoggedOn',
       'SteamAPI_ISteamFriends_GetPersonaName': 'fake_GetPersonaName', 'SteamAPI_ISteamFriends_GetFriendCount': 'fake_GetFriendCount',
       'SteamAPI_ISteamFriends_GetFriendByIndex': 'fake_GetFriendByIndex', 'SteamAPI_ISteamFriends_GetFriendPersonaName': 'fake_GetFriendPersonaName',
       'SteamAPI_ISteamFriends_GetFriendRelationship': 'fake_GetFriendRelationship', 'SteamAPI_ISteamFriends_GetFriendGamePlayed': 'fake_GetFriendGamePlayed',
       'SteamAPI_ISteamMatchmaking_CreateLobby': 'fake_CreateLobby', 'SteamAPI_ISteamMatchmaking_JoinLobby': 'fake_JoinLobby',
       'SteamAPI_ISteamMatchmaking_LeaveLobby': 'fake_LeaveLobby', 'SteamAPI_ISteamMatchmaking_GetLobbyOwner': 'fake_GetLobbyOwner',
       'SteamAPI_ISteamMatchmaking_GetNumLobbyMembers': 'fake_GetNumLobbyMembers', 'SteamAPI_ISteamMatchmaking_GetLobbyMemberByIndex': 'fake_GetLobbyMemberByIndex',
       'SteamAPI_ISteamMatchmaking_GetLobbyMemberLimit': 'fake_GetLobbyMemberLimit', 'SteamAPI_ISteamMatchmaking_RequestLobbyData': 'fake_RequestLobbyData',
       'SteamAPI_ISteamMatchmaking_SetLobbyData': 'fake_SetLobbyData', 'SteamAPI_ISteamMatchmaking_GetLobbyData': 'fake_GetLobbyData',
       'SteamAPI_ISteamMatchmaking_SetLobbyType': 'fake_SetLobbyType', 'SteamAPI_ISteamMatchmaking_SetLobbyJoinable': 'fake_SetLobbyJoinable',
       'SteamAPI_ISteamMatchmaking_InviteUserToLobby': 'fake_InviteUserToLobby', 'SteamAPI_ISteamUtils_IsAPICallCompleted': 'fake_IsAPICallCompleted',
       'SteamAPI_ISteamUtils_GetAPICallResult': 'fake_GetAPICallResult', 'SteamAPI_RegisterCallback': 'fake_RegisterCallback',
       'SteamAPI_UnregisterCallback': 'fake_UnregisterCallback', 'SteamAPI_RunCallbacks': 'fake_RunCallbacks',
       'SteamAPI_ISteamClient_GetISteamGenericInterface': 'fake_GetISteamGenericInterface',
       'SteamAPI_ISteamMatchmaking_SetLobbyMemberData': 'fake_SetLobbyMemberData', 'SteamAPI_ISteamMatchmaking_GetLobbyMemberData': 'fake_GetLobbyMemberData',
       'SteamAPI_ISteamUtils_IsOverlayEnabled': 'fake_IsOverlayEnabled', 'SteamAPI_ISteamFriends_ActivateGameOverlayInviteDialog': 'fake_ActivateGameOverlayInviteDialog'}
b = open(sys.argv[1], 'rb').read()
pe = struct.unpack_from('<I', b, 0x3c)[0]
opt = pe + 24
secs = [struct.unpack_from('<8sIIII', b, opt + struct.unpack_from('<H', b, pe + 20)[0] + 40 * i) for i in range(struct.unpack_from('<H', b, pe + 6)[0])]
def off(rva):
    for _, vs, va, rs, rp in secs:
        if va <= rva < va + max(vs, rs): return rva - va + rp
exp_rva = struct.unpack_from('<I', b, opt + 96)[0]
e = off(exp_rva)
n_names, names_rva = struct.unpack_from('<I', b, e + 24)[0], struct.unpack_from('<I', b, e + 32)[0]
names = []
for i in range(n_names):
    p = off(struct.unpack_from('<I', b, off(names_rva) + 4 * i)[0])
    names.append(b[p:b.index(b'\0', p)].decode())
missing = set(OWN) - set(names)
assert not missing, missing
with open('steam_api.def', 'w') as f:
    f.write('LIBRARY steam_api.dll\nEXPORTS\n')
    for n in names:
        f.write(f'    {n}={OWN[n]}\n' if n in OWN else f'    {n}=steam_api_real.{n}\n')
print(len(names), 'exports,', len(OWN), 'faked')

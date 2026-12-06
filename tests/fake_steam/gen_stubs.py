"""Generates default (do-nothing) overrides for every pure virtual of the Steamworks networking
interfaces, except the ones fake_steam.cpp implements itself. Output: stubs.inc.
Usage: python gen_stubs.py <Steamworks public/steam folder>"""
import re
import sys

H = sys.argv[1]
OWN = {'ISteamNetworkingSockets': {'CreateListenSocketP2P', 'ConnectP2P', 'AcceptConnection', 'CloseConnection',
        'CloseListenSocket', 'SendMessageToConnection', 'ReceiveMessagesOnConnection', 'GetConnectionInfo',
        'GetIdentity', 'InitAuthentication', 'GetAuthenticationStatus', 'RunCallbacks', 'ConfigureConnectionLanes',
        'GetConnectionRealTimeStatus', 'FlushMessagesOnConnection', 'SendMessages'},
       'ISteamNetworkingUtils': {'GetRelayNetworkStatus', 'AllocateMessage'}}
BS = chr(92)
out = []
for cls, header in [('ISteamNetworkingSockets', 'isteamnetworkingsockets.h'), ('ISteamNetworkingUtils', 'isteamnetworkingutils.h')]:
    text = open(f'{H}/{header}', encoding='utf-8', errors='replace').read()
    body = text[text.index('class ' + cls):]
    body = body[:body.index('\n};')]
    body = re.sub(r'//[^\n]*', '', body)
    out.append(f'#define STUBS_{cls} {BS}')
    for m in re.finditer(r'virtual\s+([^;{}()]+?)\s*\b(\w+)\s*\(([^;]*?)\)\s*(const)?\s*=\s*0\s*;', body, re.S):
        ret, name, args, const = m.group(1).strip(), m.group(2), ' '.join(m.group(3).split()), m.group(4) or ''
        if name in OWN[cls]:
            continue
        val = '' if ret == 'void' else ' return {};'
        out.append(f'    {ret} {name}({args}) {const} override {{{val} }} {BS}')
    out.append('')
open('stubs.inc', 'w').write('\n'.join(out) + '\n')
print(sum(1 for line in out if 'override' in line), 'stubs')

"""Bench controls for script lookup failures. No game or profile writes.

Use only with two fresh, isolated road-bench sandboxes. In the test copy's
overlay recipe append callback_edit(boot=...) to the local compiler edits. For a
first-boot pair prefix the selected source line with trigger(True) on the
instrumented copy and trigger(False) on the control. For a title pair use
MISSING in both bench evals. Preserve all four failed roots. Compare their
first-seat profile directories with compare(). Never count these controls
as spontaneous failures or treat the callback as pre-error interpreter state.
"""
import hashlib
import re

MISSING = 'drqa-misspelled-x71'
CHECKS = ('//', 'nip', 'drop', 'lt', 'dup', MISSING)


def callback_edit(*, boot):
    """New bench words only. Delegate to the original cleanup after recording."""
    count = '"16+"'
    for value in reversed(range(16)):
        count = f'dup {value} = if "{value}" else {count} then'
    bits = ['compile? if "1" else "0" then "lookup-compile.txt" $swrite',
            '"seen" "lookup-callback.txt" $swrite',
            'voc.depth '+count+' "lookup-depth.txt" $swrite drop']
    for i, name in enumerate(CHECKS):
        # A hit leaves the entry beneath its success flag. Leaving it on
        # the stack changes the native error even if the trace still matches.
        bits.append(f'"{name}" find if drop "1" else "0" then "lookup-check{i}.txt" $swrite')
    record = ' '.join(bits)
    anchor = 'doerror!'
    body = '\n: drqa-observe '+record+' handle-error ;\n\' drqa-observe doerror!\n'
    if boot:
        body += ': drqa-before '+record.replace('lookup-', 'before-')+' ; immediate\n'
    return dict(old=anchor, new=anchor+body)


def trigger(instrumented):
    return (('drqa-before ' if instrumented else '')+MISSING+' ').encode('ascii')


def _sample(folder, prefix):
    def field(name, allowed):
        raw = (folder/f'{prefix}-{name}.txt').read_bytes()
        if raw not in allowed:
            raise ValueError('Unexpected callback value')
        return raw.decode('ascii')

    field('callback', (b'seen',))
    depths = [str(i).encode() for i in range(16)]+[b'16+']
    return dict(compiling=field('compile', (b'0', b'1')) == '1',
                depth=field('depth', depths),
                found=[field(f'check{i}', (b'0', b'1')) == '1' for i in range(len(CHECKS))])


def _report(folder):
    logs = list(folder.glob('dr2c_log*.txt'))
    if len(logs) != 1:
        raise ValueError('Expected exactly one private native log')
    raw = logs[0].read_bytes()
    _, marker, body = raw.partition(b'ERROR:')
    if not marker or b'ERROR:' in body or b'RISKY CODE' in raw or b'CALL TRACE:' not in body:
        raise ValueError('Missing or ambiguous control failure')
    match = re.match(rb' not found at " ([^"]+) " in INTERPRET on line (\d{1,7}),', body)
    if not match or match[1] != MISSING.encode():
        raise ValueError('Not the deliberate missing word')
    return int(match[2]), hashlib.sha256(body.strip()).hexdigest()


def compare(control, observed, *, boot):
    """Return fixed fields only. Native logs and all game text stay private."""
    for folder in (control, observed):
        if not (folder.parent.parent.parent/'preserve-failure.txt').is_file():
            raise ValueError('Expected preserved isolated seats')
    if any(control.glob('lookup-*.txt')) or any(control.glob('before-*.txt')):
        raise ValueError('Control contains probe output')
    line, digest = _report(control)
    if _report(observed) != (line, digest):
        raise ValueError('Probe changed the native error or stack')
    result = dict(line=line, report_sha256=digest, callback=_sample(observed, 'lookup'))
    if boot:
        result['before'] = _sample(observed, 'before')
    elif any(observed.glob('before-*.txt')):
        raise ValueError('Unexpected compile probe in title control')
    return result

"""Make the art spec's images and videos with Google's Gemini API (optional; docs/ART_SPEC.md):

  generate_art.py plan                          the calls the spec needs and their cost (no API call)
  generate_art.py styles [--family F ...] [--tries N]
      a style reference for each family: WORK/style/F-try1.png ...; approve one by copying it to
      WORK/style/F.png (every later image of the family is made with it as a reference)
  generate_art.py images [--family F ...] [--job J ...] [--batch] [--tries N] [--force]
      the jobs' images: WORK/generated/JOB.png (variants: JOB-v2.png ...), with the family's
      approved style reference (and --ref FILE ...); jobs whose image exists are skipped (resume)
  generate_art.py collect                       fetch the results of batches sent with --batch
  generate_art.py stills [--shot S ...]         the videos' first frames: WORK/video/SHOT.png
  generate_art.py videos [--shot S ...] [--fast] [--tries N]
      each shot with Veo from its first frame: WORK/video/SHOT.mp4 (long-running: rerun to resume)

The key comes from $GEMINI_API_KEY (or $GOOGLE_API_KEY) and is never written anywhere. WORK is
build/art (--work DIR). Each call's result is saved as soon as it arrives, and WORK/state.json
remembers the batches and video operations in flight, so an interrupted run resumes where it
stopped. Then tools/import_art.py job JOB WORK/generated/JOB.png puts the art into the pack.

The Batch API (--batch) costs about half; its results come back within hours (collect)."""
import argparse
import base64
import io
import json
import os
import sys
import time
import urllib.error
import urllib.request

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import packlib  # noqa: E402

API = 'https://generativelanguage.googleapis.com/v1beta'
INLINE_BATCH_LIMIT = 15 * 1024 * 1024       # (the API takes up to 20 MB of inline requests)


# ---- HTTP ----

def api_key():
    key = os.environ.get('GEMINI_API_KEY') or os.environ.get('GOOGLE_API_KEY')
    if not key:
        sys.exit('set GEMINI_API_KEY to your Gemini API key')
    return key


def call(method, url, body=None, raw=False, retries=4):
    data = json.dumps(body).encode() if body is not None else None
    for attempt in range(retries):
        req = urllib.request.Request(url, data=data, method=method,
                                     headers={'x-goog-api-key': api_key(), 'Content-Type': 'application/json'})
        try:
            with urllib.request.urlopen(req, timeout=600) as r:
                payload = r.read()
                return payload if raw else json.loads(payload)
        except urllib.error.HTTPError as e:
            text = e.read().decode(errors='replace')[:500]
            if e.code in (429, 500, 502, 503, 504) and attempt + 1 < retries:
                wait = 20 * (attempt + 1)
                print('  HTTP %d, again in %d s: %s' % (e.code, wait, text[:120]))
                time.sleep(wait)
                continue
            sys.exit('HTTP %d from %s: %s' % (e.code, url.split('?')[0], text))
        except urllib.error.URLError as e:
            if attempt + 1 < retries:
                time.sleep(10)
                continue
            sys.exit('network error: %s' % e)


# ---- the spec and the work folder ----

class Work:
    def __init__(self, args):
        self.dir = args.work
        os.makedirs(self.dir, exist_ok=True)
        with open(packlib.pack_path('art_spec.json')) as f:
            self.spec = json.load(f)
        self.state_path = os.path.join(self.dir, 'state.json')
        self.state = json.load(open(self.state_path)) if os.path.exists(self.state_path) else {'batches': [], 'videos': {}}

    def save_state(self):
        tmp = self.state_path + '.tmp'
        with open(tmp, 'w') as f:
            json.dump(self.state, f, indent=1)
        os.replace(tmp, self.state_path)

    def path(self, *parts):
        p = os.path.join(self.dir, *parts)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        return p


def image_part(path, max_side=1024):
    """A reference image, reduced (the request stays small) as inline data."""
    from PIL import Image
    im = Image.open(path).convert('RGB')
    s = max_side / max(im.size)
    if s < 1:
        im = im.resize((round(im.width * s), round(im.height * s)), Image.LANCZOS)
    buf = io.BytesIO()
    im.save(buf, 'JPEG', quality=90)
    return {'inline_data': {'mime_type': 'image/jpeg', 'data': base64.b64encode(buf.getvalue()).decode()}}


def request(prompt, refs, aspect, size):
    parts = [{'text': prompt}] + [image_part(r) for r in refs]
    if refs:
        parts[0]['text'] += (' Match the style, palette, outline and lighting of the reference image(s) exactly; '
                             'do not copy their subjects.')
    return {'contents': [{'role': 'user', 'parts': parts}],
            'generationConfig': {'responseModalities': ['IMAGE'],
                                 'imageConfig': {'aspectRatio': aspect, 'imageSize': size}}}


def save_image(response, out):
    for cand in response.get('candidates', []):
        for part in cand.get('content', {}).get('parts', []):
            data = part.get('inlineData') or part.get('inline_data')
            if data and data.get('data'):
                with open(out, 'wb') as f:
                    f.write(base64.b64decode(data['data']))
                return True
    print('  no image in the response: %s' % json.dumps(response)[:300])
    return False


def model(work):
    return work.spec['models']['image']


# ---- the work list ----

def style_tasks(work, args):
    for fam in work.spec['families']:
        if args.family and fam['id'] not in args.family:
            continue
        if os.path.exists(work.path('style', fam['id'] + '.png')) and not args.force:
            continue
        for t in range(1, args.tries + 1):
            out = work.path('style', '%s-try%d.png' % (fam['id'], t))
            if os.path.exists(out) and not args.force:
                continue
            yield out, request(fam['reference_prompt'], args.ref or [], '16:9', args.size)


def image_tasks(work, args):
    for job in work.spec['jobs']:
        if args.family and job['family'] not in args.family:
            continue
        if args.job and job['id'] not in args.job:
            continue
        style = work.path('style', job['family'] + '.png')
        refs = ([style] if os.path.exists(style) else []) + (args.ref or [])
        if not os.path.exists(style) and not args.no_style:
            print('  %s: no approved style reference %s (run styles first, or --no-style)' % (job['id'], style))
            continue
        for v in range(1, job.get('variants', 1) + 1):
            for t in range(1, args.tries + 1):
                name = job['id'] + ('-v%d' % v if v > 1 else '') + ('-try%d' % t if t > 1 else '')
                out = work.path('generated', name + '.png')
                if os.path.exists(out) and not args.force:
                    continue
                prompt = job['prompt'] + (' (Another hand, variant %d.)' % v if v > 1 else '')
                yield out, request(prompt, refs, job['aspect'], job['image_size'] if args.size == 'auto' else args.size)


def still_tasks(work, args):
    for shot in work.spec['video']['shots']:
        if args.shot and shot['id'] not in args.shot:
            continue
        out = work.path('video', shot['id'] + '.png')
        if os.path.exists(out) and not args.force:
            continue
        style = work.path('style', 'opening.png' if shot['part'] == 'opening' else 'screens.png')
        refs = [style] if os.path.exists(style) else []
        yield out, request(shot['still_prompt'], refs, '16:9', '2K' if args.size == 'auto' else args.size)


def run_tasks(work, tasks, args):
    tasks = list(tasks)
    if not tasks:
        print('nothing to make (all done)')
        return
    if args.dry_run:
        for out, _ in tasks:
            print('  would make %s' % out)
        print('%d calls' % len(tasks))
        return
    if args.batch:
        return send_batches(work, tasks)
    url = '%s/models/%s:generateContent' % (API, model(work))
    for k, (out, req) in enumerate(tasks):
        print('[%d/%d] %s' % (k + 1, len(tasks), out))
        if save_image(call('POST', url, req), out):
            print('  saved')


def send_batches(work, tasks):
    """Batches of inline requests (under the size limit), each request keyed by its output file."""
    url = '%s/models/%s:batchGenerateContent' % (API, model(work))
    pending = {o for b in work.state['batches'] for o in b['outputs']}
    tasks = [(o, r) for o, r in tasks if o not in pending]
    chunk, size = [], 0
    chunks = []
    for out, req in tasks:
        n = len(json.dumps(req))
        if chunk and size + n > INLINE_BATCH_LIMIT:
            chunks.append(chunk)
            chunk, size = [], 0
        chunk.append((out, req))
        size += n
    if chunk:
        chunks.append(chunk)
    for chunk in chunks:
        body = {'batch': {'display_name': 'recol-art-%d' % int(time.time()),
                          'input_config': {'requests': {'requests': [
                              {'request': req, 'metadata': {'key': os.path.relpath(out, work.dir)}}
                              for out, req in chunk]}}}}
        op = call('POST', url, body)
        name = op.get('name') or op.get('metadata', {}).get('name')
        work.state['batches'].append({'name': name, 'outputs': [o for o, _ in chunk], 'sent': time.time()})
        work.save_state()
        print('batch %s: %d requests sent; "generate_art.py collect" fetches the results' % (name, len(chunk)))


def find_key(obj, key):
    if isinstance(obj, dict):
        if key in obj:
            return obj[key]
        for v in obj.values():
            r = find_key(v, key)
            if r is not None:
                return r
    elif isinstance(obj, list):
        for v in obj:
            r = find_key(v, key)
            if r is not None:
                return r
    return None


def collect(work, args):
    left = []
    for b in work.state['batches']:
        op = call('GET', '%s/%s' % (API, b['name']))
        state = find_key(op, 'state') or ('done' if op.get('done') else 'running')
        print('%s: %s' % (b['name'], state))
        if not op.get('done'):
            left.append(b)
            continue
        responses = find_key(op, 'inlinedResponses')
        if isinstance(responses, dict):
            responses = responses.get('inlinedResponses', [])
        for k, item in enumerate(responses or []):
            key = (item.get('metadata') or {}).get('key')
            out = os.path.join(work.dir, key) if key else b['outputs'][k]
            if 'response' in item and save_image(item['response'], out):
                print('  saved %s' % out)
            elif 'error' in item:
                print('  %s: %s' % (out, item['error']))
    work.state['batches'] = left
    work.save_state()


# ---- video ----

def videos(work, args):
    name = work.spec['models']['video_fast' if args.fast else 'video']
    for shot in work.spec['video']['shots']:
        if args.shot and shot['id'] not in args.shot:
            continue
        for t in range(1, args.tries + 1):
            out = work.path('video', '%s%s.mp4' % (shot['id'], '-try%d' % t if t > 1 else ''))
            if os.path.exists(out) and not args.force:
                continue
            still = work.path('video', shot['id'] + '.png')
            if not os.path.exists(still):
                print('%s: no first frame %s (run stills first)' % (shot['id'], still))
                break
            ops = work.state['videos']
            if out not in ops:
                if args.dry_run:
                    print('  would make %s (%d s)' % (out, shot['seconds']))
                    continue
                with open(still, 'rb') as f:
                    b64 = base64.b64encode(f.read()).decode()
                body = {'instances': [{'prompt': shot['video_prompt'],
                                       'image': {'bytesBase64Encoded': b64, 'mimeType': 'image/png'}}],
                        'parameters': {'aspectRatio': '16:9', 'durationSeconds': shot['seconds'],
                                       'resolution': '720p'}}
                op = call('POST', '%s/models/%s:predictLongRunning' % (API, name), body)
                ops[out] = op['name']
                work.save_state()
                print('%s: started (%s)' % (out, op['name']))
    # the operations in flight: wait for them (rerun to resume)
    ops = work.state['videos']
    while ops and not args.dry_run:
        for out, op_name in list(ops.items()):
            op = call('GET', '%s/%s' % (API, op_name))
            if not op.get('done'):
                continue
            if 'error' in op:
                print('%s: failed: %s' % (out, op['error']))
            else:
                uri = find_key(op, 'uri')
                data = call('GET', uri, raw=True) if uri else None
                if data:
                    with open(out, 'wb') as f:
                        f.write(data)
                    print('%s: saved' % out)
            del ops[out]
            work.save_state()
        if ops:
            print('%d videos in progress...' % len(ops))
            time.sleep(15)


# ---- the plan ----

def plan(work, args):
    spec = work.spec
    c = spec['cost']
    fams = {}
    for j in spec['jobs']:
        f = fams.setdefault(j['family'], [0, 0, 0])
        f[0] += j.get('variants', 1)
        f[1] += sum(1 for e in j['entries'] if e)
    print('%-12s %6s %8s' % ('family', 'calls', 'entries'))
    for f, (calls, entries, _) in sorted(fams.items()):
        print('%-12s %6d %8d' % (f, calls, entries))
    print()
    print(c['note'])
    print('expected image calls: %d -> USD %.2f standard, %.2f batch' % (
        c['image_calls_expected'], c['usd_images_standard'], c['usd_images_batch']))
    print('video: %d shots, %d s x %d tries -> USD %.2f (Veo 3.1 Fast 720p) or %.2f (Veo 3.1)' % (
        c['video_shots'], c['video_seconds'], c['video_tries'], c['usd_video_fast'], c['usd_video_standard']))
    done = sum(1 for j in spec['jobs'] if os.path.exists(os.path.join(work.dir, 'generated', j['id'] + '.png')))
    print('made so far: %d of %d jobs (%s)' % (done, len(spec['jobs']), work.dir))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('command', choices=['plan', 'styles', 'images', 'collect', 'stills', 'videos'])
    ap.add_argument('--work', default=os.path.join(packlib.REPO, 'build', 'art'))
    ap.add_argument('--family', action='append')
    ap.add_argument('--job', action='append')
    ap.add_argument('--shot', action='append')
    ap.add_argument('--ref', action='append', help='more reference images (up to 13 with the style)')
    ap.add_argument('--tries', type=int, default=1)
    ap.add_argument('--size', default='auto', help='1K, 2K or 4K (default: the spec\'s, 2K)')
    ap.add_argument('--batch', action='store_true')
    ap.add_argument('--fast', action='store_true', help='Veo 3.1 Fast')
    ap.add_argument('--force', action='store_true')
    ap.add_argument('--no-style', action='store_true')
    ap.add_argument('--dry-run', action='store_true')
    args = ap.parse_args()
    if args.command == 'styles' and args.size == 'auto':
        args.size = '2K'
    if args.command == 'styles' and args.tries == 1:
        args.tries = 3
    work = Work(args)
    if args.command == 'plan':
        plan(work, args)
    elif args.command == 'styles':
        run_tasks(work, style_tasks(work, args), args)
    elif args.command == 'images':
        run_tasks(work, image_tasks(work, args), args)
    elif args.command == 'collect':
        collect(work, args)
    elif args.command == 'stills':
        run_tasks(work, still_tasks(work, args), args)
    elif args.command == 'videos':
        videos(work, args)


if __name__ == '__main__':
    main()

# L'aiguilleur derrière un frontal (tests/sessions-public, 3.60, docs/conceptions/3-web-public.md, § 6, patch 6) : un
# client qui joue le frontal, sur 127.0.0.1, et donne l'adresse du visiteur dans « X-Forwarded-For ».
# Usage : public.py <partie> <port> ; parties : gardes, adresses, connexion, plein, secure, ailleurs.
import http.client, re, sys, time, urllib.parse
partie, port = sys.argv[1], int(sys.argv[2])
NOM = 'site.exemple.ch'
def req(m, chemin, cookie=None, de=None, hote=NOM, origine=None, champs=None):
    c = http.client.HTTPConnection('127.0.0.1', port, timeout=30)
    h = {'Host': hote}
    corps = None
    if cookie: h['Cookie'] = cookie
    if de: h['X-Forwarded-For'] = de
    if champs is not None:
        corps = urllib.parse.urlencode(champs)
        h['Content-Type'] = 'application/x-www-form-urlencoded'
    if origine: h['Origin'] = origine
    c.request(m, chemin, body=corps, headers=h)
    r = c.getresponse()
    return r.status, dict(r.getheaders()), r.read().decode('utf-8', 'replace')
def entrer(de=None):
    s, h, _ = req('GET', '/', de=de)
    return s, h.get('Set-Cookie', '').split(';')[0]
def q(b): return re.search(r'name="q" value="(\d+)"', b).group(1)
def envoyer(ck, champs, de=None, origine='http://' + NOM):
    # après cinq essais faux le programme s'arrête : sa page finale reste deux secondes après la dernière requête
    # (ATTENTE_FIN), puis la session s'arrête et renaît à la visite suivante
    for k in range(5):
        s, h, b = req('GET', '/', ck, de)
        if s != 200: return s, b
        if 'name="q"' in b: break
        time.sleep(3)
    d = {'q': q(b), 'action': 'envoyer'}; d.update(champs)
    s, h, b = req('POST', '/reponse', ck, de, origine=origine, champs=d)
    if s in (302, 303): s, h, b = req('GET', '/', ck, de)
    return s, b

if partie == 'gardes':
    s, h, b = req('GET', '/')
    cookie = h.get('Set-Cookie', '')
    print('entrée sans jeton :', s, h.get('Location'), 'HttpOnly' in cookie, 'SameSite=Strict' in cookie, 'Secure' in cookie)
    ck = cookie.split(';')[0]
    s, h, b = req('GET', '/', ck)
    print('page :', s, 'type="password"' in b)
    print('hôte 127.0.0.1 :', req('GET', '/', ck, hote=f'127.0.0.1:{port}')[0])
    print('hôte inconnu :', req('GET', '/', ck, hote='evil.ch')[0])
    print('hôte avec un port :', req('GET', '/', ck, hote=f'{NOM}:{port}')[0])
    d = {'q': q(b), 'action': 'envoyer', 'c0': 'x', 'c1': 'y'}
    print('envoi sans cookie :', req('POST', '/reponse', origine='http://' + NOM, champs=d)[0])
    print('autre origine :', req('POST', '/reponse', ck, origine='http://evil.ch', champs=d)[0])
    print('origine en https, sans --cookie-secure :', req('POST', '/reponse', ck, origine='https://' + NOM, champs=d)[0])
    print('sans origine :', req('POST', '/reponse', ck, champs=d)[0])
    s, ck2 = entrer()
    print('cookie inconnu, nouveau visiteur :', req('GET', '/', 'grym_aiguilleur=' + '0' * 32)[0])
    print('toujours debout :', req('GET', '/', ck)[0])

if partie == 'adresses':
    # douze visiteurs de douze adresses : aucun ne bloque les autres (sans l'en-tête, tous seraient 127.0.0.1)
    print('douze adresses :', sorted(set(entrer(f'203.0.113.{k}')[0] for k in range(1, 13))))
    # une adresse, onze visiteurs : le onzième attend
    r = [entrer('198.51.100.50')[0] for k in range(11)]
    print('une adresse :', r[0], r[9], r[10])
    # la dernière adresse de la liste est celle que le frontal a vue ; les autres, le visiteur les a écrites
    print('liste, la dernière freinée :', entrer('192.0.2.6, 198.51.100.50')[0])
    print('liste, la dernière libre :', entrer('198.51.100.50, 192.0.2.7')[0])
    # deux en-têtes : le dernier est celui du frontal
    c = http.client.HTTPConnection('127.0.0.1', port, timeout=30)
    c.putrequest('GET', '/', skip_host=True)
    c.putheader('Host', NOM); c.putheader('X-Forwarded-For', '192.0.2.8'); c.putheader('X-Forwarded-For', '198.51.100.50')
    c.endheaders()
    print('deux en-têtes, le dernier freiné :', c.getresponse().status)
    # IPv6 : le frein compte par réseau (/64)
    r = [entrer(f'2001:db8:1:2::{k:x}')[0] for k in range(1, 12)]
    print('IPv6, un réseau :', r[0], r[9], r[10])
    print('IPv6, un autre réseau :', entrer('2001:db8:1:3::1')[0])
    print('IPv6, la forme longue du réseau freiné :', entrer('2001:0db8:0001:0002:aaaa:bbbb:cccc:dddd')[0])
    # une adresse illisible : comptée comme le frontal lui-même, jamais crue
    print('illisible :', entrer('pas une adresse')[0])

if partie == 'connexion':
    A, B = '198.51.100.20', '198.51.100.21'
    s, ck = entrer(A)
    r = []
    for k in range(10):
        s, b = envoyer(ck, {'c0': f'inconnu{k}', 'c1': 'faux-faux'}, A)
        r.append(s)
    print('les neuf premiers essais faux sont servis :', sorted(set(r[:9])))
    s, b = req('GET', '/', ck, A)[0::2]
    print('le onzième :', s, "Trop d'essais de connexion" in b)
    print('un nouveau visiteur de la même adresse :', entrer(A)[0])
    s, ckb = entrer(B)
    s, b = envoyer(ckb, {'c0': 'ana', 'c1': 'secret123'}, B)
    print('une autre adresse se connecte :', s, 'Ta couleur' in b)
    s, ckb2 = entrer(B)
    for k in range(10): envoyer(ckb2, {'c0': f'inconnu{k}', 'c1': 'faux-faux'}, B)
    print('son voisin non connecté, après dix essais faux :', req('GET', '/', ckb2, B)[0])
    s, b = req('GET', '/', ckb, B)[0::2]
    print('le visiteur connecté reste servi :', s, 'Ta couleur' in b)
    # un mot de passe faux pour un nom juste compte aussi
    C = '198.51.100.22'
    s, ckc = entrer(C)
    for k in range(10): envoyer(ckc, {'c0': 'ana', 'c1': 'faux-faux'}, C)
    print('dix mots de passe faux :', req('GET', '/', ckc, C)[0])

if partie == 'plein':
    r = []
    premier = None
    for k in range(32):
        de = f'203.0.113.{k + 1}'
        s, ck = entrer(de)
        premier = premier or (ck, de)
        r.append((s, req('GET', '/', ck, de)[0]))
    print('trente-deux visiteurs :', sorted(set(r)))
    s, h, b = req('GET', '/', de='203.0.113.99')
    print('le trente-troisième :', s, h.get('Retry-After'), h.get('Content-Type'), '<title>Le site est plein</title>' in b,
          'Toutes les places du site sont prises' in b, 'Set-Cookie' in h)
    print('le premier reste servi :', req('GET', '/', premier[0], premier[1])[0])

if partie == 'secure':
    s, h, b = req('GET', '/')
    cookie = h.get('Set-Cookie', '')
    ck = cookie.split(';')[0]
    print('cookie :', s, 'Secure' in cookie, 'HttpOnly' in cookie)
    b = req('GET', '/', ck)[2]
    d = {'q': q(b), 'action': 'envoyer', 'c0': 'inconnu', 'c1': 'faux-faux'}
    print('origine en http :', req('POST', '/reponse', ck, origine='http://' + NOM, champs=d)[0])
    print('origine en https :', req('POST', '/reponse', ck, origine='https://' + NOM, champs=d)[0] != 403)

if partie == 'ailleurs':
    # le frontal déclaré est une autre machine : ce client, sur 127.0.0.1, n'est pas cru
    r = [entrer(f'203.0.113.{k}')[0] for k in range(1, 12)]
    print("l'en-tête d'un autre que le frontal :", r[0], r[9], r[10])

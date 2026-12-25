# ft_ping

[English](README.md) | Français

Une réimplémentation en C de la commande `ping` d'inetutils-2.0, qui envoie des requêtes ICMP echo à une adresse IPv4 ou un nom d'hôte et affiche des statistiques d'aller-retour.

## Contexte

C'est un projet du cursus 42. Le programme s'utilise en ligne de commande, tourne jusqu'à Ctrl-C, puis affiche les statistiques.

## Fonctionnement

Le programme ouvre un socket ICMP brut et construit lui-même chaque requête echo, checksum Internet compris. La première requête part immédiatement, puis un minuteur `SIGALRM` en déclenche une par seconde. Une boucle unique attend dans `pselect` un paquet ou un signal. `SIGINT` et `SIGALRM` sont bloqués en dehors de l'attente ; ils ne peuvent donc pas arriver entre le test des drapeaux et le début de l'attente. La seule exception est un bref déblocage après chaque paquet reçu, car `pselect` ne délivre pas les signaux en attente quand le socket est déjà lisible.

Un socket brut reçoit tout le trafic ICMP de la machine ; chaque paquet est donc filtré. Une réponse est acceptée si elle porte l'identifiant du processus. Une erreur ICMP, comme « Time to live exceeded », n'est affichée que si elle cite une requête du programme.

L'heure d'envoi est écrite dans la charge utile de 56 octets et revient dans la réponse ; le temps d'aller-retour ne demande donc aucune table des requêtes en attente. Les réponses en double sont détectées avec un bit par numéro de séquence. La moyenne et l'écart type sont calculés à partir d'une somme et d'une somme des carrés cumulées.

## Dépendances

- Linux, avec les droits root ou la capacité `CAP_NET_RAW` pour l'exécution
- Un compilateur C accessible sous le nom `cc`
- `make`
- La bibliothèque mathématique (`libm`)
- `sudo` et `setcap` pour `make setcap`

## Compilation et utilisation

```sh
make
```

`make clean` supprime `build/`, `make fclean` supprime aussi les exécutables, et `make re` recompile tout.

```
./ft_ping [-v] [-h | -?] <destination>
```

`-h` et `-?` affichent l'aide, sans aucun privilège.

```sh
./ft_ping -h
```

Un ping vers la machine locale. Chaque réponse affiche une ligne comme `64 bytes from 127.0.0.1: icmp_seq=0 ttl=64 time=0.061 ms`.

```sh
sudo ./ft_ping 127.0.0.1
```

Avec `-v`, la première ligne indique aussi l'identifiant, et les erreurs ICMP sont accompagnées d'un dump des en-têtes cités.

```sh
sudo ./ft_ping -v localhost
```

Pour se passer de `sudo` ensuite, donner la capacité au binaire. Un binaire recompilé en a de nouveau besoin.

```sh
make setcap
./ft_ping 127.0.0.1
```

Après un ping, le code de sortie vaut 0 si au moins une réponse est arrivée et 1 sinon. Une erreur d'utilisation donne 64, et un échec d'initialisation, d'envoi ou de réception donne 1.

Compiler et lancer les tests unitaires des fonctions de paquets, de statistiques et d'affichage. Ils ne demandent aucun privilège.

```sh
make test
```

`make debug` ajoute des traces de debug, AddressSanitizer et UndefinedBehaviorSanitizer. `make ttltest` construit un binaire qui envoie les paquets avec un TTL de 1, pour que le premier routeur réponde « Time to live exceeded ».

```sh
make ttltest
sudo ./ft_ping 8.8.8.8
```

# Corrigé des messages codés

Les échantillons chiffrés utilisent l’alphabet latin `A` à `Z`. Les caractères hors de cet alphabet sont traités comme indiqué ci-dessous. Le clair attendu de chaque échantillon figure dans `clairs/`, sous le même nom.

| Message | Procédé | Paramètres |
|---|---|---|
| `message_01.txt` | César | Décalage de `+3` au chiffrement. Conserver la casse, les accents, les chiffres et la ponctuation tels quels. |
| `message_02.txt` | César | Décalage de `−7` au chiffrement. Le clair fourni est déjà normalisé en majuscules sans accents. |
| `message_03.txt` | ROT13 | Décalage de `13` dans les deux sens. Conserver la casse et les caractères hors `A–Z` / `a–z`. |
| `message_04.txt` | Vigenère | Clé `ORAGE`. Le clair fourni est en majuscules sans accents. Avancer la clé à chaque lettre `A–Z`. |
| `message_05.txt` | Encodage Base64 | Décoder le Base64, puis interpréter les octets en UTF‑8. |

Pour les exercices de César, soustraire le décalage indiqué au rang de chaque lettre modulo 26. Pour Vigenère, soustraire les rangs des lettres de la clé répétée, avec `A = 0`.

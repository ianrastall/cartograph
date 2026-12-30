"""For cities.py: what the sources call differently, or lack."""
# (country, city): other names
ALIASES = {
    ('Belarus', 'Gomel'): ["Homyel'"],
    ('Belgium', 'Ghent'): ['Gent'],
    ('Greece', 'Patras'): ['Pátra'],
    ('Haiti', 'Cap-Haïtien'): ['Okap', 'Cap Haitien'],
    ('Qatar', 'Al Khor'): ['Al Khawr'],
    ('Yemen', 'Taiz'): ["Ta'izz", 'Ta‘izz'],
    ('Denmark', 'København'): ['Copenhagen'],
    ('Kazakhstan', 'Nur-Sultan'): ['Astana'],
}
# (country, city): longitude, latitude, region, time zone
PLACES = {
    ('Bangladesh', 'Rajshahi'): (88.6, 24.37, 'Rajshahi', 'Asia/Dhaka'),
    ('Papua New Guinea', 'Lae'): (147.0, -6.73, 'Morobe', 'Pacific/Port_Moresby'),
    ('Türkiye', 'Istanbul'): (28.98, 41.01, 'Istanbul', 'Europe/Istanbul'),
    ('Türkiye', 'İzmir'): (27.15, 38.42, 'İzmir', 'Europe/Istanbul'),
    ('Türkiye', 'Antalya'): (30.7, 36.89, 'Antalya', 'Europe/Istanbul'),
    ('Vietnam', 'Cần Thơ'): (105.78, 10.04, 'Cần Thơ', 'Asia/Ho_Chi_Minh'),
    ('United States of America', 'New York'): (-74.006, 40.7143, 'New York', 'America/New_York'),
    ('Bangladesh', 'Khulna'): (89.55, 22.82, 'Khulna', 'Asia/Dhaka'),
    ('Bangladesh', 'Chittagong'): (91.8, 22.34, 'Chattogram', 'Asia/Dhaka'),
    ('Italy', 'Palermo'): (13.35, 38.12, 'Palermo', 'Europe/Rome'),
    ('Haiti', 'Cap-Haïtien'): (-72.2, 19.76, 'Nord', 'America/Port-au-Prince'),
}

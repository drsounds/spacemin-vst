`hands.jpg` is `left_hands.jpg` from [MediaPipe's test data](https://storage.googleapis.com/mediapipe-assets/left_hands.jpg)
(Apache License 2.0). `hands.mp4` shows it for a second, to try the camera code on:

    ffmpeg -loop 1 -i hands.jpg -t 1 -r 30 -vf scale=640:-2 -c:v libx264 -pix_fmt yuv420p hands.mp4

`body.jpg` is `pose.jpg` from [the same place](https://storage.googleapis.com/mediapipe-assets/pose.jpg) (Apache License
2.0), made smaller. `body-hands.jpg` is `male_full_height_hands.jpg` from
[there](https://storage.googleapis.com/mediapipe-assets/male_full_height_hands.jpg) (Apache License 2.0).

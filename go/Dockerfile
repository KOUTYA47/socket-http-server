FROM golang:1.25-alpine AS build
WORKDIR /app
COPY go.mod ./
COPY *.go ./
RUN go build -o httpserver .

FROM alpine:3.20
WORKDIR /app
COPY --from=build /app/httpserver .
COPY static/ ./static/
EXPOSE 8080
CMD ["./httpserver"]

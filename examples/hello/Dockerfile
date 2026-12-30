FROM busybox:1.37.0
WORKDIR /site
COPY index.html .
RUN test -s index.html
EXPOSE 8080
USER 65534
CMD ["httpd", "-f", "-p", "8080"]
